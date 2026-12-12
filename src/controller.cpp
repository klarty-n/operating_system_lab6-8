#include "controller.h"

#include <cerrno>
#include <climits>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <unistd.h>

void Controller::answer(const std::string& text) {
    std::cout << text << std::endl;
    if (!std::cout) throw std::runtime_error("Cannot write to stdout");
}

int Controller::node_id(const std::string& text) {
    long long id;
    if (!integer(text, id) || id < INT_MIN || id > INT_MAX)
        throw std::invalid_argument("Invalid node id");
    return static_cast<int>(id);
}

void Controller::terminate(pid_t pid, int signal) {
    if (pid > 0 && kill(pid, signal) == -1 && errno != ESRCH)
        throw std::runtime_error(std::string("kill: ") + std::strerror(errno));
}

bool Controller::send(int id, std::uint64_t number, const std::string& command) {
    return forward(children, Request {number, path_to(nodes, id), command});
}

std::uint64_t Controller::remember(Kind kind, int id, int parent) {
    std::uint64_t number = next_request++;
    pending.emplace(number, Pending {kind, id, parent});
    return number;
}

void Controller::check_timeouts() {
    long long now = now_ms();

    std::vector<std::uint64_t> expired;
    for (const auto& entry : pending)
        if (now >= entry.second.deadline) expired.push_back(entry.first);

    for (std::uint64_t number : expired) {
        const auto& request = pending.at(number);
        fail(number, request.kind == Kind::Create && request.parent == -1 ?
             "Node startup timeout" : "Node is unavailable");
    }
    if (heartbeat > 0) {
        for (auto& entry : nodes) {
            if (!entry.second.warned && now - entry.second.last_beat >= 4 * heartbeat) {
                answer("Heartbit: node " + std::to_string(entry.first) + " is unavailable now");
                entry.second.warned = true;
            }
        }
    }
    if (!removal || !removal->stopping) return;
    pid_t pid = nodes.at(removal->id).pid;

    if (kill(pid, 0) == -1) {
        if (errno != ESRCH) throw std::runtime_error(std::string("kill(check node): ") + std::strerror(errno));
        nodes.erase(removal->id);
        removal.reset();
        topology_busy = false;
        answer("Ok");
    } else if (!removal->forced && now - removal->stop_time >= 200) {
        terminate(pid, SIGKILL);
        removal->forced = true;
    } else if (now - removal->stop_time >= request_timeout) {
        removal.reset();
        topology_busy = false;
        answer("Error: Cannot reap removed node");
    }
}

void Controller::read_input() {
    char buffer[4096];
    ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));

    if (count < 0) {
        if (errno == EINTR) return;
        throw std::runtime_error(std::string("read: ") + std::strerror(errno));
    }
    if (count == 0) {
        eof = true;
        if (!input.empty()) { 
            commands.push_back(std::move(input)); 
            input.clear(); 
        }
        return;
    }
    input.append(buffer, static_cast<std::size_t>(count));
    std::size_t start = 0, end;
    while ((end = input.find('\n', start)) != std::string::npos) {
        commands.push_back(input.substr(start, end - start));
        start = end + 1;
    }
    input.erase(0, start);
}

Controller::Controller() {
    children.bind();
    endpoint = children.endpoint();
}

void Controller::run() {
    log_line("[controller pid=" + std::to_string(getpid()) + "] started");
    while (!stopped) {
        reap_children();
        dispatch();

        if (eof && commands.empty() && pending.empty() && !topology_busy){
            break;
        }
        
        zmq_pollitem_t events[] = {{children.get(), 0, ZMQ_POLLIN, 0}, {nullptr, eof ? -1 : STDIN_FILENO, ZMQ_POLLIN, 0}};
        int result = zmq_poll(events, 2, 10);
        if (result < 0) {
            if (zmq_errno() == EINTR) continue;
            throw std::runtime_error(std::string("zmq_poll: ") + zmq_strerror(zmq_errno()));
        }

        if (stopped) break;
        if (events[0].revents & ZMQ_POLLIN) {
            std::string message = receive_from(children);
            if (!stopped) on_message(message);
        }
        if (!eof && (events[1].revents & (ZMQ_POLLIN | ZMQ_POLLERR))) read_input();
        check_timeouts();
    }
}
