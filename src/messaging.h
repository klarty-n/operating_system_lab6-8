#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <zmq.h>

// общие ресурсы zeromq внутри одного процесса
struct Context {
    void* value;
    // создаёт контекст zeromq
    Context();
    // освобождает контекст zeromq
    ~Context();
    // запрещает копирование контекста
    Context(const Context&) = delete;
    // запрещает присваивание контекста
    Context& operator=(const Context&) = delete;
};

// сокет zeromq с автоматическим закрытием
class Socket {
public:
    // создаёт сокет нужного типа и задаёт тайм-ауты
    Socket(Context& context, int type);
    // закрывает сокет zeromq
    ~Socket();
    // запрещает копирование сокета
    Socket(const Socket&) = delete;
    // запрещает присваивание сокета
    Socket& operator=(const Socket&) = delete;
    // возвращает указатель на сокет для функций zeromq
    void* get() const { return value_; }
    // задаёт числовую настройку сокета
    void option(int name, int value);
    // задаёт id узла для выбора соединения родителем
    void identity(int id);
    // открывает локальный адрес со свободным портом
    void bind();
    // подключает сокет к указанному адресу
    void connect(const std::string& endpoint);
    // отключает сокет от указанного адреса
    void disconnect(const std::string& endpoint);
    // возвращает адрес сокета с назначенным портом после bind
    std::string endpoint() const;
private:
    void* value_;
};

// отправляет текст одним сообщением
bool send_text(Socket& socket, const std::string& text);
// отправляет текст выбранному ребёнку через router
bool send_to(Socket& router, int child, const std::string& text);
// читает одну часть сообщения из сокета
std::string receive(Socket& socket);
// читает тело сообщения из router пропуская id отправителя
std::string receive_from(Socket& router);

// номер маршрут и команда для передачи узлу
struct Request {
    std::uint64_t number = 0;
    std::vector<int> path;
    std::string command;
};
// собирает запрос в строку для отправки
std::string encode(const Request& request);
// разбирает строку в номер маршрут и команду
Request decode(const std::string& text);
// передаёт запрос следующему узлу и сокращает маршрут
bool forward(Socket& router, Request request);
