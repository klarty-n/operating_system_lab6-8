#include "common.h"

#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstring>
#include <iostream>
#include <sstream>
#include <unistd.h>

void log_line(const std::string& text) {
    const std::string line = text + '\n';
    std::size_t offset = 0;
    while (offset < line.size()) {
        ssize_t count = write(STDERR_FILENO, line.data() + offset, line.size() - offset);
        if (count > 0) offset += static_cast<std::size_t>(count);
        else if (count < 0 && errno == EINTR) continue;
        else {
            // в stderr уже не удалось записать поэтому в stdout отправляем сообщение об ошибке
            std::cout << "Error: write(stderr): " << std::strerror(errno) << std::endl;
            return;
        }
    }
}

long long now_ms() {
    const auto now = std::chrono::steady_clock::now();
    const auto elapsed = now.time_since_epoch();
    const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed);

    return elapsed_ms.count();
}

bool integer(const std::string& text, long long& value) {
    if (text.empty()) return false;
    const char* end = text.data() + text.size();
    auto result = std::from_chars(text.data(), end, value);
    // ошибки нет и прочитали до конца
    return result.ec == std::errc() && result.ptr == end;
}

std::vector<std::string> words(const std::string& text) {
    std::istringstream input(text);
    std::vector<std::string> result;
    std::string word;
    while (input >> word) result.push_back(word);
    return result;
}
