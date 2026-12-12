#include "controller.h"

#include <sstream>
#include <stdexcept>

void Controller::fail(std::uint64_t number, std::string reason) {
    auto found = pending.find(number);
    if (found == pending.end()) return;
    Pending request = found->second;
    pending.erase(found);
    if (request.kind == Kind::Create) {
        terminate(nodes.at(request.id).pid, SIGKILL);
        nodes.erase(request.id);
        topology_busy = false;
        if (reason == "Node is unavailable") reason = "Parent is unavailable";
        answer("Error: " + reason);
    } else if (request.kind == Kind::Exec) {
        answer("Error:" + std::to_string(request.id) + ": " + reason);
    } else if (request.kind == Kind::Check) {
        removal.reset();
        topology_busy = false;
        answer("Error: " + reason);
    } else {
        removal->failed = true;
        if (--removal->moving == 0) stop_removed();
    }
}

void Controller::on_message(const std::string& message) {
    std::istringstream stream(message);
    char type;
    if (!(stream >> type)) throw std::runtime_error("Invalid worker reply");
    if (type == 'B') {
        int id;
        if (!(stream >> id)) throw std::runtime_error("Invalid heartbeat");
        auto node = nodes.find(id);
        if (node != nodes.end()) {
            node->second.last_beat = now_ms();
            node->second.warned = false;
        }
        return;
    }
    std::uint64_t number;
    if (!(stream >> number)) throw std::runtime_error("Invalid request number");

    if (type == 'M') {
        int id, parent;
        pid_t pid;
        if (!(stream >> id >> pid >> parent)) throw std::runtime_error("Invalid move reply");
        reparent(nodes, id, pid, parent);
        auto move = pending.find(number);
        if (move != pending.end() && move->second.kind == Kind::Move && move->second.id == id) {
            pending.erase(move);
            if (--removal->moving == 0) stop_removed();
        }
        return;
    }
    auto found = pending.find(number);
    if (found == pending.end()) {

        if (type == 'S' || type == 'C') {
            int id;
            pid_t pid;
            if (stream >> id >> pid) terminate(pid, SIGKILL);
        }
        return;
    }
    Pending request = found->second;
    if (type == 'S' || type == 'C') {
        int id;
        pid_t pid;
        if (!(stream >> id >> pid) || request.kind != Kind::Create || id != request.id || pid <= 0)
            throw std::runtime_error("Invalid create reply");
        nodes.at(id).pid = pid;
        if (type == 'S') return;
        if (!(stream >> nodes.at(id).endpoint)) throw std::runtime_error("Missing worker endpoint");
        nodes.at(id).last_beat = now_ms();
        pending.erase(found);
        topology_busy = false;
        answer("Ok: " + std::to_string(pid));
    } else if (type == 'E') {
        std::string reason;
        std::getline(stream >> std::ws, reason);
        fail(number, reason);
    } else if (type == 'R') {
        std::string result;
        std::getline(stream >> std::ws, result);
        pending.erase(found);
        if (request.kind == Kind::Exec) answer(result);
        else if (request.kind == Kind::Check) move_children();
        else throw std::runtime_error("Unexpected reply");

    } else {
        throw std::runtime_error("Unknown worker reply");
    }
}
