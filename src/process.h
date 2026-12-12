#pragma once

#include <csignal>
#include <cstdint>
#include <string>
#include <sys/types.h>

extern volatile sig_atomic_t stopped;
void install_signals();
void reap_children();
std::string worker_path();
pid_t spawn_worker(const std::string& path, int id, const std::string& parent,
                   std::uint64_t request, int heartbeat, int& group);


struct ProcessGroup {
    int id = 0;
    ~ProcessGroup();
};
