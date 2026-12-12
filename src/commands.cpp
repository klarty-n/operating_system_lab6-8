#include "controller.h"

#include <climits>
#include <stdexcept>
#include <utility>

void Controller::create(int id, int parent) {
    if (id == -1) { answer("Error: Id -1 is reserved for controller"); return; }
    if (nodes.count(id)) { answer("Error: Already exists"); return; }
    if (parent != -1 && !nodes.count(parent)) { answer("Error: Parent not found"); return; }
    nodes.emplace(id, Node {parent, -1, "", now_ms(), false});
    std::uint64_t number = 0;
    try {
        number = remember(Kind::Create, id, parent);
        topology_busy = true;
        if (parent == -1) {
            nodes.at(id).pid = spawn_worker(executable, id, endpoint, number, heartbeat, group.id);
        } else if (!send(parent, number, "create " + std::to_string(id) + " " + std::to_string(heartbeat))) {
            fail(number, "Parent is unavailable");
        }
    } catch (...) {
        auto found = nodes.find(id);
        if (found != nodes.end()) {
            try { terminate(found->second.pid, SIGKILL); }
            catch (const std::exception& error) { log_line(error.what()); }
            nodes.erase(found);
        }
        pending.erase(number);
        topology_busy = false;
        throw;
    }
}

void Controller::remove(int id) {
    if (!nodes.count(id)) { answer("Error: Not found"); return; }
    std::uint64_t number = remember(Kind::Check, id);
    removal = Removal {id};
    topology_busy = true;
    if (!send(id, number, "check")) fail(number, "Node is unavailable");
}

void Controller::stop_removed() {
    if (removal->failed) {
        removal.reset();
        topology_busy = false;
        answer("Error: Node is unavailable");
        return;
    }
    terminate(nodes.at(removal->id).pid, SIGTERM);
    removal->stopping = true;
    removal->stop_time = now_ms();
}

void Controller::move_children() {
    int id = removal->id;
    int parent = nodes.at(id).parent;
    const std::string destination = parent == -1 ? endpoint : nodes.at(parent).endpoint;
    for (int child : children_of(nodes, id)) {
        std::uint64_t number = remember(Kind::Move, child, parent);
        ++removal->moving;
        send(child, number, "move " + std::to_string(parent) + " " + destination);
    }
    if (removal->moving == 0) stop_removed();
}

void Controller::dispatch() {
    while (!topology_busy && !commands.empty()) {

        std::vector<std::string> args = words(commands.front());
        if (args.empty()) { commands.pop_front(); continue; }

        if ((args[0] == "create" || args[0] == "remove") && !pending.empty()) return;

        std::string command = std::move(commands.front());
        commands.pop_front();
        try {
            if (args[0] == "create" && args.size() == 3) {
                create(node_id(args[1]), node_id(args[2]));
            } else if (args[0] == "remove" && args.size() == 2) {
                remove(node_id(args[1]));
            } else if (args[0] == "exec" && args.size() >= 2) {
                int id = node_id(args[1]);
                if (!nodes.count(id)) { answer("Error:" + args[1] + ": Not found"); continue; }
                std::string operation = "exec";
                for (std::size_t i = 2; i < args.size(); ++i) operation += " " + args[i];
                std::uint64_t number = remember(Kind::Exec, id);
                if (!send(id, number, operation)) fail(number, "Node is unavailable");
            } else if (args[0] == "heartbit" && args.size() == 2) {
                long long interval;
                if (!integer(args[1], interval) || interval <= 0 || interval > INT_MAX)
                    throw std::invalid_argument("Invalid heartbit interval");
                heartbeat = static_cast<int>(interval);
                long long now = now_ms();
                for (auto& entry : nodes) {
                    entry.second.last_beat = now;
                    entry.second.warned = false;
                    send(entry.first, 0, "heartbit " + std::to_string(heartbeat));
                }
                answer("Ok");
            } else {
                throw std::invalid_argument("Invalid command");
            }
        } catch (const std::invalid_argument& error) {

            answer(std::string("Error: ") + error.what());
        }
    }
}
