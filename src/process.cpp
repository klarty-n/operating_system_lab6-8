#include "process.h"
#include "common.h"

#include <cerrno>
#include <cstring>
#include <iostream>
#include <limits.h>
#include <spawn.h>
#include <stdexcept>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char** environ;
volatile sig_atomic_t stopped = 0;

namespace {
void stop_handler(int) { 
    stopped = 1; 
}
void posix_check(int code, const char* operation) {
    if (code != 0) throw std::runtime_error(std::string(operation) + ": " + std::strerror(code));
}
}

void install_signals() {
    struct sigaction action {};
    action.sa_handler = stop_handler;
    if (sigemptyset(&action.sa_mask) == -1 || sigaction(SIGINT, &action, nullptr) == -1 || sigaction(SIGTERM, &action, nullptr) == -1)
        throw std::runtime_error(std::string("sigaction: ") + std::strerror(errno));
    action.sa_handler = SIG_IGN;
    if (sigaction(SIGPIPE, &action, nullptr) == -1)
        throw std::runtime_error(std::string("sigaction(SIGPIPE): ") + std::strerror(errno));
}

void reap_children() {
    while (true) {
        pid_t pid = waitpid(-1, nullptr, WNOHANG);
        if (pid > 0) continue;
        if (pid == 0 || (pid < 0 && errno == ECHILD)) return;
        if (errno == EINTR) continue;
        throw std::runtime_error(std::string("waitpid: ") + std::strerror(errno));
    }
}

ProcessGroup::~ProcessGroup() {
    if (id <= 0) return;
    if (kill(-id, SIGTERM) == -1 && errno != ESRCH) perror("kill(SIGTERM)");

    const long long deadline = now_ms() + 250;
    while (now_ms() < deadline) {
        try { reap_children(); }
        catch (const std::exception& error) { 
            std::cerr << error.what() << '\n'; 
        }
        if (kill(-id, 0) == -1) {
            if (errno == ESRCH) break;
            perror("kill(check group)");
            break;
        }
        struct timespec delay {0, 10000000};
        while (nanosleep(&delay, &delay) == -1) {
            if (errno != EINTR) { 
                perror("nanosleep"); 
                break; 
            }
        }
    }
    if (kill(-id, SIGKILL) == -1 && errno != ESRCH) perror("kill(SIGKILL)");
    while (true) {
        if (waitpid(-1, nullptr, 0) > 0) continue;
        if (errno == EINTR) continue;
        if (errno != ECHILD) perror("waitpid(cleanup)");
        break;
    }
}

std::string worker_path() {
    char buffer[PATH_MAX];
    ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer));
    if (length < 0) throw std::runtime_error(std::string("readlink: ") + std::strerror(errno));
    if (length == static_cast<ssize_t>(sizeof(buffer)))
        throw std::runtime_error("Executable path is too long");
    std::string path(buffer, static_cast<std::size_t>(length));
    return path.substr(0, path.find_last_of('/') + 1) + "worker";
}

pid_t spawn_worker(const std::string& path, int id, const std::string& parent,                   std::uint64_t request, int heartbeat, int& group) {

    std::string id_text = std::to_string(id);
    std::string request_text = std::to_string(request);
    std::string heartbeat_text = std::to_string(heartbeat);
    char* arguments[] = {const_cast<char*>(path.c_str()), id_text.data(),
        const_cast<char*>(parent.c_str()), request_text.data(), heartbeat_text.data(), nullptr};

    posix_spawnattr_t attributes;
    
    posix_check(posix_spawnattr_init(&attributes), "posix_spawnattr_init");
    pid_t pid = -1;
    try {
        if (group >= 0) {
            if (group > 0 && kill(-group, 0) == -1) {
                if (errno != ESRCH)
                    throw std::runtime_error(std::string("kill(check group): ") + std::strerror(errno));
                group = 0;
            }
            posix_check(posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP),
                        "posix_spawnattr_setflags");
            posix_check(posix_spawnattr_setpgroup(&attributes, group), "posix_spawnattr_setpgroup");
        }
        posix_check(posix_spawn(&pid, path.c_str(), nullptr, &attributes, arguments, environ),
                    "posix_spawn");
        if (group == 0) group = pid;
    } catch (...) {
        int result = posix_spawnattr_destroy(&attributes);
        if (result != 0) std::cerr << "posix_spawnattr_destroy: " << std::strerror(result) << '\n';
        throw;
    }
    posix_check(posix_spawnattr_destroy(&attributes), "posix_spawnattr_destroy");
    return pid;
}
