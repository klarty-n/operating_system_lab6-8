#include "controller.h"

#include <cerrno>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <sys/prctl.h>
#include <unistd.h>

// настраивает сигналы и запускает управляющий процесс
int main() {
    try {
        install_signals();
        // после смерти промежуточного процесса его потомков подбирает controller
        if (prctl(PR_SET_CHILD_SUBREAPER, 1) == -1)
            throw std::runtime_error(std::string("prctl: ") + std::strerror(errno));
        Controller controller;
        controller.run();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "[controller pid=" << getpid() << "] Error: " << error.what() << '\n';
        return 1;
    }
}
