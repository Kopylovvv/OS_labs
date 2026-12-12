#pragma once

#include <memory>
#include <string>

long long now_ms();
int worker(const std::string &dir, int number, int id, int period, int owner);

class Context {
public:
    void *handle;
    std::string dir;

    explicit Context(const std::string &directory);
    ~Context();
    Context(const Context &) = delete;
    Context &operator=(const Context &) = delete;
};

class Queue {
    void *socket = nullptr;

public:
    Queue(const Context &ctx, int number, bool receiver);
    ~Queue();
    Queue(const Queue &) = delete;
    Queue &operator=(const Queue &) = delete;

    bool send(const std::string &text);
    std::string receive();
    bool poll(int timeout, bool *input = nullptr);
};

struct Link {
    int target = -1;
    std::unique_ptr<Queue> out;

    bool forward(const Context &ctx, int next, const std::string &text);
};
