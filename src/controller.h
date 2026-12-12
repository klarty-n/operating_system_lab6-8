#pragma once

#include "common.h"
#include "messaging.h"
#include "process.h"
#include "tree.h"

#include <deque>
#include <optional>

// управляет узлами и обрабатывает команды пользователя
class Controller {
    static constexpr long long request_timeout = 2000;
    enum class Kind { Create, Exec, Check, Move };
    
    // ожидание ответа с типом операции и крайним сроком
    struct Pending {
        Kind kind;
        int id;
        int parent;
        long long deadline = now_ms() + request_timeout;
    };
    // состояние удаления узла и переноса его детей
    struct Removal {
        int id;
        int moving = 0;
        bool failed = false;
        bool stopping = false;
        bool forced = false;
        long long stop_time = 0;
    };

    ProcessGroup group;
    Context context;
    Socket children {context, ZMQ_ROUTER};
    std::string endpoint;
    std::string executable = worker_path();
    Tree nodes;
    std::map<std::uint64_t, Pending> pending;
    std::deque<std::string> commands;
    std::optional<Removal> removal;
    std::uint64_t next_request = 1;
    int heartbeat = 0;
    bool topology_busy = false;
    bool eof = false;
    std::string input;

    // выводит ответ пользователю
    static void answer(const std::string& text);
    // читает id узла и проверяет диапазон int
    static int node_id(const std::string& text);
    // отправляет сигнал процессу с указанным pid
    static void terminate(pid_t pid, int signal);
    // строит маршрут и отправляет команду узлу
    bool send(int id, std::uint64_t number, const std::string& command);
    // выдаёт номер запроса и сохраняет ожидание ответа
    std::uint64_t remember(Kind kind, int id, int parent = -1);
    // проверяет ожидания ответов heartbeat и завершение удаления
    void check_timeouts();
    // читает ввод и складывает полные строки в очередь
    void read_input();

    // начинает создание узла у указанного родителя
    void create(int id, int parent);
    // начинает удаление узла с переносом его детей
    void remove(int id);
    // отправляет sigterm узлу после переноса детей
    void stop_removed();
    // просит детей перейти к родителю удаляемого узла
    void move_children();
    // разбирает и выполняет команды из очереди
    void dispatch();

    // заканчивает запрос с ошибкой и убирает его ожидание
    void fail(std::uint64_t number, std::string reason);
    // обрабатывает ответ или heartbeat от вычислительной сети
    void on_message(const std::string& message);

public:
    // открывает router и сохраняет его адрес
    Controller();
    // принимает команды и сообщения до завершения программы
    void run();
};
