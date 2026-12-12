#include "messaging.h"
#include "process.h"

#include <cerrno>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
// собирает исключение с последней ошибкой zeromq
std::runtime_error zmq_error(const char* operation) {
    return std::runtime_error(std::string(operation) + ": " + zmq_strerror(zmq_errno()));
}
// отправляет одну часть сообщения с указанными флагами
bool send_frame(Socket& socket, const std::string& text, int flags) {
    int result;
    do {
        result = zmq_send(socket.get(), text.data(), text.size(), flags);
    } while (result < 0 && zmq_errno() == EINTR && !stopped);

    if (result >= 0) return true;

    if (zmq_errno() == EAGAIN || zmq_errno() == EHOSTUNREACH ||
        (zmq_errno() == EINTR && stopped)) {
            return false;
        }
    throw zmq_error("zmq_send");
}
}

Context::Context() : value(zmq_ctx_new()) {
    if (!value) throw zmq_error("zmq_ctx_new");
}
Context::~Context() {
    while (zmq_ctx_term(value) == -1) {
        if (zmq_errno() == EINTR) continue;
        std::cerr << "zmq_ctx_term: " << zmq_strerror(zmq_errno()) << '\n';
        break;
    }
}

Socket::Socket(Context& context, int type) : value_(zmq_socket(context.value, type)) {
    if (!value_) throw zmq_error("zmq_socket");
    try {
        option(ZMQ_LINGER, 0);
        option(ZMQ_SNDTIMEO, 20);
        option(ZMQ_RCVTIMEO, 100);
        if (type == ZMQ_ROUTER) {
            // 	выкинуть ошибку при невозможности адресовать сообщение 
            option(ZMQ_ROUTER_MANDATORY, 1);
            option(ZMQ_ROUTER_HANDOVER, 1);
        }
    } catch (...) {
        if (zmq_close(value_) == -1) std::cerr << "zmq_close: " << zmq_strerror(zmq_errno()) << '\n';
        throw;
    }
}
Socket::~Socket() {
    if (zmq_close(value_) == -1) std::cerr << "zmq_close: " << zmq_strerror(zmq_errno()) << '\n';
}
void Socket::option(int name, int value) {
    if (zmq_setsockopt(value_, name, &value, sizeof(value)) == -1)
        throw zmq_error("zmq_setsockopt");
}
void Socket::identity(int id) {
    std::string text = std::to_string(id);
    if (zmq_setsockopt(value_, ZMQ_ROUTING_ID, text.data(), text.size()) == -1)
        throw zmq_error("zmq_setsockopt(identity)");
}
void Socket::bind() {
    if (zmq_bind(value_, "tcp://127.0.0.1:*") == -1) throw zmq_error("zmq_bind");
}
void Socket::connect(const std::string& endpoint) {
    if (zmq_connect(value_, endpoint.c_str()) == -1) throw zmq_error("zmq_connect");
}
void Socket::disconnect(const std::string& endpoint) {
    if (zmq_disconnect(value_, endpoint.c_str()) == -1) throw zmq_error("zmq_disconnect");
}

std::string Socket::endpoint() const {
    char buffer[256];
    std::size_t size = sizeof(buffer);
    if (zmq_getsockopt(value_, ZMQ_LAST_ENDPOINT, buffer, &size) == -1)
        throw zmq_error("zmq_getsockopt(endpoint)");
    return std::string(buffer);
}

bool send_text(Socket& socket, const std::string& text) { 
    return send_frame(socket, text, 0); 
}

bool send_to(Socket& router, int child, const std::string& text) {
    // id отправляем, потом команду уже
    if (!send_frame(router, std::to_string(child), ZMQ_SNDMORE)) return false;
    return send_frame(router, text, 0);
}

std::string receive(Socket& socket) {
    zmq_msg_t message;
    if (zmq_msg_init(&message) == -1) throw zmq_error("zmq_msg_init");
    int result;

    do { result = zmq_msg_recv(&message, socket.get(), 0); }
    while (result < 0 && zmq_errno() == EINTR && !stopped);

    if (result < 0) {
        int saved = zmq_errno();
        if (zmq_msg_close(&message) == -1) std::cerr << "zmq_msg_close failed\n";
        if (saved == EINTR && stopped) return {};
        throw std::runtime_error(std::string("zmq_msg_recv: ") + zmq_strerror(saved));
    }
    std::string text;
    try { 
        text.assign(static_cast<char*>(zmq_msg_data(&message)), zmq_msg_size(&message)); 
    }
    catch (...) {
        if (zmq_msg_close(&message) == -1) std::cerr << "zmq_msg_close failed\n";
        throw;
    }
    if (zmq_msg_close(&message) == -1) throw zmq_error("zmq_msg_close");
    return text;
}

std::string receive_from(Socket& router) {
    // первая часть сообщение ROUTER содержит id отправителя
    receive(router); 
    return stopped ? std::string() : receive(router);
}
std::string encode(const Request& request) {
    std::ostringstream output;
    output << "Q " << request.number << ' ' << request.path.size();
    for (int id : request.path) output << ' ' << id;
    output << ' ' << request.command;
    return output.str();
}
Request decode(const std::string& text) {
    std::istringstream input(text);
    char kind;
    std::size_t count;
    Request request;
    
    if (!(input >> kind >> request.number >> count) || kind != 'Q' || count > text.size())
        throw std::runtime_error("Invalid request");
    for (std::size_t i = 0; i < count; ++i) {
        int id;
        if (!(input >> id)) throw std::runtime_error("Invalid route");
        request.path.push_back(id);
    }
    std::getline(input >> std::ws, request.command);
    return request;
}
bool forward(Socket& router, Request request) {
    if (request.path.empty()) return false;
    int child = request.path.front();
    request.path.erase(request.path.begin());
    return send_to(router, child, encode(request));
}
