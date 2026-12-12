#pragma once

#include <string>
#include <vector>

struct Branch {
    int number;
    int size = 1;
    int left = -1;
    int right = -1;
    std::string path;
};

class Tree {
    std::vector<Branch> nodes;

    int size(int index) const;

public:
    void insert(int number);
    void erase(int number);
    int root() const;
    std::string route(int number) const;
};
