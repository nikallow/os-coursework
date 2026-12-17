#include "client/presentation.hpp"

#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>

#include "ipc/validation.hpp"

namespace messenger {

TerminalOutput::~TerminalOutput() { pthread_mutex_destroy(&mutex_); }

bool TerminalOutput::write(const std::string& text) {
    const int lock_error = pthread_mutex_lock(&mutex_);

    if (lock_error != 0) {
        std::fprintf(stderr, "FATAL: stdout mutex lock failed: rc=%d\n", lock_error);
        std::_Exit(1);
    }

    size_t offset = 0;

    while (!failed_ && offset < text.size()) {
        const ssize_t count = ::write(STDOUT_FILENO, text.data() + offset, text.size() - offset);

        if (count > 0) {
            offset += count;
        } else if (count < 0 && errno == EINTR) {
            continue;
        } else {
            failed_ = true;
        }
    }

    const bool ok = !failed_;

    const int unlock_error = pthread_mutex_unlock(&mutex_);

    if (unlock_error != 0) {
        std::fprintf(stderr, "FATAL: stdout mutex unlock failed: rc=%d\n", unlock_error);
        std::_Exit(1);
    }

    return ok;
}

bool TerminalOutput::write_message(const InboxMessage& message) {
    const size_t size = std::min(message.text_size, kMaxMessageSize);
    std::string text(message.text, size);

    for (char& ch : text) {
        const auto byte = static_cast<unsigned char>(ch);

        if (byte < 0x20 || byte == 0x7F) {
            ch = '?';
        }
    }

    const char* const sender = validate_login(message.sender) ? message.sender : "unknown";

    return write("[" + std::string(sender) + "] " + text + "\n");
}

}
