#pragma once

#include "common.h"

#include <map>
#include <string>
#include <vector>
#include <sys/types.h>

// сведения об одном вычислительном узле
struct Node {
    int parent;
    pid_t pid = -1;
    std::string endpoint;
    long long last_beat = now_ms();
    bool warned = false;
};


// таблица узлов по их id
using Tree = std::map<int, Node>;

// строит путь от controller до узла
std::vector<int> path_to(const Tree& nodes, int id);
// возвращает id непосредственных детей узла
std::vector<int> children_of(const Tree& nodes, int parent);
// обновляет родителя узла после переподключения
void reparent(Tree& nodes, int id, pid_t pid, int parent);
