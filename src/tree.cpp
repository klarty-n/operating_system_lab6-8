#include "tree.h"

#include <algorithm>

std::vector<int> path_to(const Tree& nodes, int id) {
    std::vector<int> path;
    while (id != -1) {
        path.push_back(id);
        id = nodes.at(id).parent;
    }
    std::reverse(path.begin(), path.end());
    return path;
}

std::vector<int> children_of(const Tree& nodes, int parent) {
    std::vector<int> children;
    for (const auto& entry : nodes)
        if (entry.second.parent == parent) children.push_back(entry.first);
    return children;
}

void reparent(Tree& nodes, int id, pid_t pid, int parent) {
    auto node = nodes.find(id);
    if (node != nodes.end() && node->second.pid == pid && (parent == -1 || nodes.count(parent))) {
        node->second.parent = parent;
        node->second.last_beat = now_ms();
        node->second.warned = false;
    }
}
