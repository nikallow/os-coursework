#include <signal.h>

#include <cstdio>

#include "common/signals.hpp"
#include "server/server.hpp"

namespace {

volatile sig_atomic_t g_stop = 0;

void handle_signal(int) {
    g_stop = 1;
}

}

int main() {
    if (!messenger::install_signal_handlers(handle_signal)) {
        std::perror("sigaction");
        return 1;
    }

    static messenger::Server server;

    if (!server.start()) {
        return 1;
    }

    std::fprintf(stderr, "Server started\n");

    const bool ok = server.run(&g_stop);
    server.shutdown();

    std::fprintf(stderr, "Server %s\n", ok ? "stopped" : "failed");

    return ok ? 0 : 1;
}
