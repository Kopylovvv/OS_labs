#include "queue.h"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <unistd.h>
#include <zmq.h>

long long now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

static std::runtime_error failure(const char *action) {
    return std::runtime_error(std::string(action) + ": " + zmq_strerror(zmq_errno()));
}

Context::Context(const std::string &directory) : dir(directory) {
    handle = zmq_ctx_new();
    if (!handle) throw failure("zmq_ctx_new");
}

Context::~Context() {
    while (zmq_ctx_term(handle) == -1) {
        if (errno != EINTR) {
            perror("zmq_ctx_term");
            break;
        }
    }
}

Queue::Queue(const Context &ctx, int number, bool receiver) {
    std::string address = "ipc://" + ctx.dir + "/" + std::to_string(number);
    socket = zmq_socket(ctx.handle, receiver ? ZMQ_PULL : ZMQ_PUSH);
    if (!socket) throw failure("zmq_socket");

    // при выходе не ждём отключившийся узел
    int zero = 0;
    int off = -1;
    if (zmq_setsockopt(socket, ZMQ_LINGER, &zero, sizeof(zero)) == -1 ||
        zmq_setsockopt(socket, ZMQ_RECONNECT_IVL, &off, sizeof(off)) == -1 ||
        (receiver ? zmq_bind(socket, address.c_str())
                  : zmq_connect(socket, address.c_str())) == -1) {
        auto error = failure("queue setup");
        if (zmq_close(socket) == -1) perror("zmq_close");
        throw error;
    }
}

Queue::~Queue() {
    if (zmq_close(socket) == -1) perror("zmq_close");
}

bool Queue::send(const std::string &text) {
    while (zmq_send(socket, text.data(), text.size(), ZMQ_DONTWAIT) == -1) {
        if (errno == EAGAIN) return false;
        if (errno != EINTR) throw failure("zmq_send");
    }
    return true;
}

std::string Queue::receive() {
    zmq_msg_t msg;
    if (zmq_msg_init(&msg) == -1) throw failure("zmq_msg_init");
    int n;
    do {
        n = zmq_msg_recv(&msg, socket, 0);
    } while (n == -1 && errno == EINTR);

    if (n == -1) {
        auto error = failure("zmq_msg_recv");
        if (zmq_msg_close(&msg) == -1) perror("zmq_msg_close");
        throw error;
    }
    std::string text(static_cast<char *>(zmq_msg_data(&msg)), n);
    if (zmq_msg_close(&msg) == -1) throw failure("zmq_msg_close");
    return text;
}

bool Queue::poll(int timeout, bool *input) {
    zmq_pollitem_t items[] = {
        {socket, 0, ZMQ_POLLIN, 0},
        {nullptr, STDIN_FILENO, ZMQ_POLLIN, 0}
    };
    if (zmq_poll(items, input ? 2 : 1, timeout) == -1) {
        if (errno == EINTR) return false;
        throw failure("zmq_poll");
    }
    if (input) *input = items[1].revents != 0;
    return items[0].revents & ZMQ_POLLIN;
}

bool Link::forward(const Context &ctx, int next, const std::string &text) {
    if (target != next) {
        out = std::make_unique<Queue>(ctx, next, false);
        target = next;
    }
    return out->send(text);
}
