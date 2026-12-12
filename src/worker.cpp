#include "common.h"
#include "messaging.h"
#include "process.h"

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <unistd.h>

namespace {
// проверяет что ключ состоит из латинских букв и цифр
bool valid_name(const std::string& name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    });
}

// читает или меняет значение в словаре узла
std::string execute(int id, std::map<std::string, long long>& dictionary,     const std::vector<std::string>& args) {
    const std::string prefix = "Ok:" + std::to_string(id);
    if ((args.size() != 2 && args.size() != 3) || !valid_name(args[1]))
        return "Error:" + std::to_string(id) + ": Invalid arguments";
    if (args.size() == 3) {
        long long value;
        if (!integer(args[2], value))
            return "Error:" + std::to_string(id) + ": Invalid integer";
        dictionary[args[1]] = value;
        return prefix;
    }
    auto found = dictionary.find(args[1]);
    if (found == dictionary.end())
        return prefix + ": '" + args[1] + "' not found";
    return prefix + ": " + std::to_string(found->second);
}

// обрабатывает запросы узла и отправляет heartbeat
int run(int id, std::string parent_endpoint, std::uint64_t creation, int heartbeat) {
    install_signals();
    Context context;
    Socket children(context, ZMQ_ROUTER);
    children.bind();
    const std::string endpoint = children.endpoint();
    Socket parent(context, ZMQ_DEALER);
    parent.identity(id);
    parent.connect(parent_endpoint);
    const std::string path = worker_path();
    const std::string label = "[worker id=" + std::to_string(id) + " pid=" + std::to_string(getpid()) + "] ";
    log_line(label + "started");

    if (!send_text(parent, "C " + std::to_string(creation) + " " + std::to_string(id) + " " + std::to_string(getpid()) + " " + endpoint)) throw std::runtime_error("Cannot announce worker");

    std::map<std::string, long long> dictionary;
    long long next_beat = now_ms();
    int inherited_group = -1; 

    while (!stopped) {
        reap_children();
        long long now = now_ms();
        if (heartbeat > 0 && now >= next_beat) {
            send_text(parent, "B " + std::to_string(id));
            next_beat = now + heartbeat;
        }
        long long timeout = heartbeat > 0 ? std::max(0LL, std::min(20LL, next_beat - now_ms())) : 20;
        zmq_pollitem_t events[] = {{parent.get(), 0, ZMQ_POLLIN, 0},  {children.get(), 0, ZMQ_POLLIN, 0}};
        int result = zmq_poll(events, 2, timeout);
        if (result < 0) {
            if (zmq_errno() == EINTR) continue;
            throw std::runtime_error(std::string("zmq_poll: ") + zmq_strerror(zmq_errno()));
        }
        if (stopped) break;
        if (events[1].revents & ZMQ_POLLIN) {
            std::string message = receive_from(children);
            if (!stopped) send_text(parent, message);
        }
        if (!(events[0].revents & ZMQ_POLLIN) || stopped) continue;
        std::string message = receive(parent);
        if (stopped) break;
        Request request = decode(message);
        
        if (!request.path.empty()) {
            if (!forward(children, request))
                send_text(parent, "E " + std::to_string(request.number) + " Node is unavailable");
            continue;
        }
        std::vector<std::string> args = words(request.command);
        if (args.empty()) throw std::runtime_error("Empty command");
        const std::string number = std::to_string(request.number);
        try {
            if (args[0] == "create" && args.size() == 3) {
                long long child_id, interval;
                if (!integer(args[1], child_id) || child_id < INT_MIN || child_id > INT_MAX || !integer(args[2], interval) || interval < 0 || interval > INT_MAX)
                    throw std::runtime_error("Invalid create arguments");
                pid_t pid = spawn_worker(path, static_cast<int>(child_id), endpoint, request.number, static_cast<int>(interval), inherited_group);
                send_text(parent, "S " + number + " " + args[1] + " " + std::to_string(pid));

            } else if (args[0] == "exec") {
                log_line(label + "exec request=" + number);
                send_text(parent, "R " + number + " " + execute(id, dictionary, args));

            } else if (args[0] == "heartbit" && args.size() == 2) {
                long long interval;
                if (!integer(args[1], interval) || interval <= 0 || interval > INT_MAX)
                    throw std::runtime_error("Invalid heartbit interval");
                heartbeat = static_cast<int>(interval);
                next_beat = now_ms();

            } else if (args[0] == "check" && args.size() == 1) {
                send_text(parent, "R " + number + " Ok");

            } else if (args[0] == "move" && args.size() == 3) {
                parent.disconnect(parent_endpoint);
                parent.connect(args[2]);
                parent_endpoint = args[2];
                send_text(parent, "M " + number + " " + std::to_string(id) + " " +  std::to_string(getpid()) + " " + args[1]);
                log_line(label + "reconnected to " + parent_endpoint);
            } else {

                throw std::runtime_error("Invalid command");
            }
        } catch (const std::bad_alloc&) {
            throw; 
        } catch (const std::exception& error) {
            send_text(parent, "E " + number + " " + error.what());
        }
    }
    log_line(label + "stopped");
    return 0;
}
}

// проверяет аргументы и запускает вычислительный узел
int main(int argc, char** argv) {
    try {
        long long id, creation, heartbeat;
        if (argc != 5 || !integer(argv[1], id) || id < INT_MIN || id > INT_MAX || id == -1 || !integer(argv[3], creation) || creation <= 0 ||
            !integer(argv[4], heartbeat) || heartbeat < 0 || heartbeat > INT_MAX)
            throw std::runtime_error("Usage: worker id parent_endpoint request heartbeat_ms");
        return run(static_cast<int>(id), argv[2], static_cast<std::uint64_t>(creation), static_cast<int>(heartbeat));
    } catch (const std::exception& error) {
        std::cerr << "[worker pid=" << getpid() << "] Error: " << error.what() << '\n';
        return 1;
    }
}
