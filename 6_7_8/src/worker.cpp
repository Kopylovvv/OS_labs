#include "queue.h"

#include <algorithm>
#include <iostream>
#include <map>
#include <sstream>
#include <unistd.h>

using Dictionary = std::map<std::string, long long>;

static std::string execute(int id, Dictionary &data, std::istringstream &in) {
    std::string name;
    long long value;
    in >> name;
    std::string result = "Ok:" + std::to_string(id);
    if (in >> value) {
        data[name] = value;
        return result;
    }

    auto it = data.find(name);
    if (it == data.end()) return result + ": '" + name + "' not found";
    return result + ": " + std::to_string(it->second);
}

int worker(const std::string &dir, int number, int id, int period, int owner) {
    Context ctx(dir);
    Queue inbox(ctx, number, true);
    Queue reply(ctx, 0, false);
    Link left, right;
    Dictionary data;
    std::string prefix = std::to_string(id) + " " + std::to_string(number) + " ";
    if (!reply.send(prefix + "ready")) return 1;

    long long next = now_ms() + period;
    while (getppid() == owner) {
        int delay = period ? std::clamp(next - now_ms(), 0LL, 250LL) : 250;
        if (inbox.poll(delay)) {
            std::istringstream in(inbox.receive());
            std::string request, action;
            in >> request >> action;
            if (action == "quit") {
                long long deadline;
                if (!(in >> deadline) || now_ms() <= deadline) break;
            }
            if (action == "heartbit") {
                in >> period;
                next = now_ms() + period;
            } else if (action == "exec") {
                std::string result = execute(id, data, in);
                if (!reply.send(prefix + request + " " + result)) {
                    std::cerr << "Reply queue full for node " << id << std::endl;
                }
            } else if (action == "L" || action == "R") {
                int child;
                std::string rest;
                if (!(in >> child)) return 1;
                std::getline(in >> std::ws, rest);
                Link &link = action == "L" ? left : right;
                if (!link.forward(ctx, child, request + " " + rest)) {
                    if (!reply.send(prefix + request + " failed")) {
                        std::cerr << "Cannot report failed request " << request << std::endl;
                    }
                }
            }
        }
        if (period && now_ms() >= next) {
            if (!reply.send(prefix + "beat")) std::cerr << "Missed heartbeat\n";
            next = now_ms() + period;
        }
    }
    return 0;
}
