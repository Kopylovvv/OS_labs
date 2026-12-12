#include "tree.h"
#include <stdexcept>

int Tree::size(int index) const {
    return index == -1 ? 0 : nodes[index].size;
}

void Tree::insert(int number) {
    Branch node{number, 1, -1, -1, ""};
    if (!nodes.empty()) {
        int i = 0;
        while (true) {
            Branch &parent = nodes[i];
            bool left = size(parent.left) <= size(parent.right);
            int &child = left ? parent.left : parent.right;
            ++parent.size;
            if (child == -1) {
                child = static_cast<int>(nodes.size());
                node.path = parent.path + (left ? "L " : "R ");
                node.path += std::to_string(number) + " ";
                break;
            }
            i = child;
        }
    }
    nodes.push_back(node);
}

void Tree::erase(int number) {
    // последняя позиция всегда лист, ставим его на освободившееся место
    Tree updated;
    for (size_t i = 0; i + 1 < nodes.size(); ++i) {
        int current = nodes[i].number;
        updated.insert(current == number ? nodes.back().number : current);
    }
    nodes.swap(updated.nodes);
}

int Tree::root() const {
    return nodes.front().number;
}

std::string Tree::route(int number) const {
    for (const Branch &node : nodes) {
        if (node.number == number) return node.path;
    }
    throw std::logic_error("no route");
}
