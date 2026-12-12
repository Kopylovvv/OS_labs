#include "queue.h"
#include "tree.h"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdlib>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <map>
#include <spawn.h>
#include <sstream>
#include <stdexcept>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
using std::string;
using std::to_string;

static volatile sig_atomic_t stopping = 0;

static void stop(int) {
    stopping = 1;
}

struct Directory {
    char path[32] = "/tmp/osi678-XXXXXX";

    Directory() {
        if (!mkdtemp(path)) throw std::runtime_error(strerror(errno));
    }

    ~Directory() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
        if (error) std::cerr << error.message() << '\n';
    }
};

struct Node {
    int number = 0;
    pid_t pid = 0;
    bool ready = false;
    bool reported = false;
    bool clean_exit = false;
    long long last = 0;
    Link control;
};

struct Request {
    int id;
    long long deadline;
};

static void finish(pid_t pid) {
    if (pid <= 0) return;
    if (kill(pid, SIGKILL) == -1 && errno != ESRCH) perror("kill");
    while (waitpid(pid, nullptr, 0) == -1) {
        if (errno != EINTR) {
            perror("waitpid");
            break;
        }
    }
}

class Controller {
    char *program;
    Directory directory;
    Context ctx{directory.path};
    Queue replies{ctx, 0, true};
    Tree tree;
    Link root;
    std::map<int, Node> nodes;
    std::map<string, Request> pending;
    int period = 0;
    int counter = 0;
    long long sequence = 0;

    void receive();
    void check_nodes();
    void service(int timeout, bool *input = nullptr);
    void drain();
    void shutdown();
    void create(int id);
    void remove(int id);
    void execute(int id, std::istringstream &line);
    void heartbit(int time);
    void command(const string &text);

public:
    explicit Controller(char *name) : program(name) {}
    void run();
    ~Controller() {
        for (auto &[id, node] : nodes) finish(node.pid);
    }
};

static void unavailable(int id) {
    std::cout << "Error:" << id << ": Node is unavailable" << std::endl;
}

void Controller::receive() {
    std::istringstream msg(replies.receive());
    int id, number;
    string tag;
    if (!(msg >> id >> number >> tag)) return;
    auto it = nodes.find(id);
    if (it == nodes.end() || it->second.number != number) return;

    Node &node = it->second;
    if (tag == "ready" || tag == "beat") {
        if (!node.pid) return;
        if (!node.ready) tree.insert(number);
        node.ready = true;
        node.last = now_ms();
        node.reported = false;
        return;
    }

    auto request = pending.find(tag);
    if (request == pending.end()) return;
    string result;
    std::getline(msg >> std::ws, result);
    if (result == "failed") unavailable(request->second.id);
    else std::cout << result << std::endl;
    pending.erase(request);
}

void Controller::check_nodes() {
    long long now = now_ms();
    for (auto &[id, node] : nodes) {
        if (node.pid > 0) {
            int status;
            pid_t done = waitpid(node.pid, &status, WNOHANG);
            if (done == -1 && errno != EINTR) throw std::runtime_error(strerror(errno));
            if (done > 0) {
                node.pid = 0;
                node.clean_exit = WIFEXITED(status) && WEXITSTATUS(status) == 0;
                if (node.ready) tree.erase(node.number);
                node.control = {};
            }
        }
        if (period && node.ready && !node.reported && !node.clean_exit &&
            now - node.last >= 4LL * period) {
            std::cout << "Heartbit: node " << id << " is unavailable now" << std::endl;
            node.reported = true;
        }
    }
    for (auto it = pending.begin(); it != pending.end();) {
        if (now >= it->second.deadline || !nodes.at(it->second.id).pid) {
            unavailable(it->second.id);
            it = pending.erase(it);
        } else {
            ++it;
        }
    }
}

void Controller::service(int timeout, bool *input) {
    if (period) {
        for (auto &[id, node] : nodes) {
            if (node.reported || !node.ready || node.clean_exit) continue;
            long long left = node.last + 4LL * period - now_ms();
            if (left < timeout) timeout = std::max(0LL, left);
        }
    }
    if (replies.poll(timeout, input)) {
        receive();
        for (int i = 0; i < 100 && replies.poll(0); ++i) receive();
    }
    check_nodes();
}

void Controller::drain() {
    while (!pending.empty() && !stopping) service(10);
}

void Controller::create(int id) {
    if (nodes.count(id)) {
        std::cout << "Error: Already exists" << std::endl;
        return;
    }
    Node &node = nodes[id];
    node.number = ++counter;
    string number = to_string(node.number), key = to_string(id);
    string time = to_string(period), owner = to_string(getpid());
    char mode[] = "--worker";
    char *args[] = {program, mode, directory.path, number.data(), key.data(),
                    time.data(), owner.data(), nullptr};
    int error = posix_spawnp(&node.pid, program, nullptr, nullptr, args, environ);
    if (error) {
        nodes.erase(id);
        std::cout << "Error: " << strerror(error) << std::endl;
        return;
    }
    long long deadline = now_ms() + 3000;
    while (!node.ready && node.pid && now_ms() < deadline && !stopping) service(10);
    if (!node.ready || !node.pid) {
        finish(node.pid);
        nodes.erase(id);
        std::cout << "Error: Worker failed to start" << std::endl;
        return;
    }
    std::cout << "Ok: " << node.pid << std::endl;
}

void Controller::remove(int id) {
    drain();
    auto it = nodes.find(id);
    if (it == nodes.end()) {
        std::cout << "Error: Not found" << std::endl;
        return;
    }
    Node &node = it->second;
    long long deadline = now_ms() + 1000;
    string message = "0 quit " + to_string(deadline);
    if (!node.pid || node.reported || !node.control.forward(ctx, node.number, message)) {
        std::cout << "Error: Node is unavailable" << std::endl;
        return;
    }
    while (node.pid && now_ms() < deadline + 100 && !stopping) service(5);
    if (!node.clean_exit) {
        std::cout << "Error: Node is unavailable" << std::endl;
        return;
    }
    nodes.erase(it);
    std::cout << "Ok" << std::endl;
}

void Controller::execute(int id, std::istringstream &line) {
    auto it = nodes.find(id);
    if (it == nodes.end()) {
        std::cout << "Error:" << id << ": Not found" << std::endl;
        return;
    }
    Node &node = it->second;
    if (!node.pid || node.reported) {
        unavailable(id);
        return;
    }

    string key, extra;
    long long value;
    bool valid = bool(line >> key) && std::all_of(key.begin(), key.end(),
        [](unsigned char ch) { return std::isalnum(ch); });
    string operation = "exec " + key;
    if (line >> std::ws && !line.eof()) {
        if (!(line >> value) || line >> extra) valid = false;
        else operation += " " + to_string(value);
    }
    if (!valid) {
        std::cout << "Error:" << id << ": Invalid arguments" << std::endl;
        return;
    }
    string tag = to_string(++sequence);
    string message = tag + " " + tree.route(node.number) + operation;
    if (!root.forward(ctx, tree.root(), message)) {
        unavailable(id);
        return;
    }
    pending[tag] = {id, now_ms() + 2000};
}

void Controller::heartbit(int time) {
    period = time;
    for (auto &[id, node] : nodes) {
        node.last = now_ms();
        node.reported = false;
        if (node.pid && !node.control.forward(ctx, node.number, "0 heartbit " + to_string(time))) {
            std::cout << "Error: Node is unavailable" << std::endl;
            return;
        }
    }
    std::cout << "Ok" << std::endl;
}

void Controller::command(const string &text) {
    std::istringstream line(text);
    string op, extra;
    int id, parent;
    if (!(line >> op)) return;
    if (op == "exit" && !(line >> extra)) {
        drain();
        stopping = 1;
        return;
    }
    if ((line >> id) && (line.eof() || std::isspace(line.peek()))) {
        if (op == "exec") return execute(id, line);
        if (op == "create") {
            line >> std::ws;
            if (line.eof() || ((line >> parent) && !(line >> extra))) return create(id);
        } else if (!(line >> extra)) {
            if (op == "remove") return remove(id);
            if (op == "heartbit" && id > 0) return heartbit(id);
        }
    }
    std::cout << "Error: Invalid command" << std::endl;
}

void Controller::shutdown() {
    period = 0;
    for (auto &[id, node] : nodes) {
        if (node.pid && !node.control.forward(ctx, node.number, "0 quit")) {
            std::cerr << "Cannot stop node " << id << std::endl;
        }
    }
    long long deadline = now_ms() + 500;
    while (now_ms() < deadline) {
        bool running = false;
        for (auto &[id, node] : nodes) {
            if (node.pid) running = true;
        }
        if (!running) break;
        service(5);
    }
}

void Controller::run() {
    string buffer;
    while (!stopping) {
        bool input = false;
        service(50, &input);
        if (!input) continue;
        char data[4096];
        ssize_t n = read(STDIN_FILENO, data, sizeof(data));
        if (n == -1 && errno == EINTR) continue;
        if (n == -1) throw std::runtime_error(strerror(errno));
        if (!n) {
            if (!buffer.empty()) command(buffer);
            drain();
            break;
        }
        buffer.append(data, n);
        size_t pos;
        while (!stopping && (pos = buffer.find('\n')) != string::npos) {
            command(buffer.substr(0, pos));
            buffer.erase(0, pos + 1);
            service(0);
        }
    }
    shutdown();
}

int main(int argc, char **argv) {
    try {
        if (argc == 7 && string(argv[1]) == "--worker") {
            return worker(argv[2], std::stoi(argv[3]), std::stoi(argv[4]),
                          std::stoi(argv[5]), std::stoi(argv[6]));
        }
        if (argc != 1) return 1;
        if (signal(SIGINT, stop) == SIG_ERR || signal(SIGTERM, stop) == SIG_ERR ||
            signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
            perror("signal");
            return 1;
        }
        Controller controller(argv[0]);
        controller.run();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
