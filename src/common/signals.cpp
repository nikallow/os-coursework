#include "common/signals.hpp"

#include <signal.h>

namespace messenger {

bool install_signal_handlers(void (*handler)(int)) {
    struct sigaction ign_sa{};
    ign_sa.sa_handler = SIG_IGN;
    sigemptyset(&ign_sa.sa_mask);

    if (sigaction(SIGPIPE, &ign_sa, nullptr) != 0) {
        return false;
    }

    struct sigaction stop_sa{};
    stop_sa.sa_handler = handler;
    sigemptyset(&stop_sa.sa_mask);

    return sigaction(SIGINT, &stop_sa, nullptr) == 0 && sigaction(SIGTERM, &stop_sa, nullptr) == 0;
}

}
