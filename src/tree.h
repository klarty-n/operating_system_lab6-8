#pragma once

#include "common.h"

#include <map>
#include <string>
#include <vector>
#include <sys/types.h>

struct Node {
    int parent;
    pid_t pid = -1;
    std::string endpoint;
    long long last_beat = now_ms();
    bool warned = false;
};


using Tree = std::map<int, Node>;

std::vector<int> path_to(const Tree& nodes, int id);
std::vector<int> children_of(const Tree& nodes, int parent);
void reparent(Tree& nodes, int id, pid_t pid, int parent);
