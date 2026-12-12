#pragma once

#include <csignal>
#include <cstdint>
#include <string>
#include <sys/types.h>

// флаг выхода из основного цикла после сигнала
extern volatile sig_atomic_t stopped;
// настраивает завершение по сигналам и игнорирование sigpipe
void install_signals();
// освобождает завершившихся детей без ожидания остальных
void reap_children();
// находит файл worker рядом с текущей программой
std::string worker_path();
// запускает worker и возвращает его pid
pid_t spawn_worker(const std::string& path, int id, const std::string& parent,
                   std::uint64_t request, int heartbeat, int& group);


// хранит номер группы worker для очистки при выходе
struct ProcessGroup {
    int id = 0;
    // завершает группу worker и дожидается потомков
    ~ProcessGroup();
};
