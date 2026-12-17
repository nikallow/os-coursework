#pragma once

#include <pthread.h>

#include <string>

#include "ipc/protocol.hpp"

namespace messenger {

class TerminalOutput {
   public:
    TerminalOutput() = default;
    ~TerminalOutput();

    TerminalOutput(const TerminalOutput&) = delete;
    TerminalOutput& operator=(const TerminalOutput&) = delete;

    bool write(const std::string& text);
    bool write_message(const InboxMessage& message);

    // Read after the receiver thread has joined.
    bool failed() const { return failed_; }

   private:
    pthread_mutex_t mutex_ = PTHREAD_MUTEX_INITIALIZER;
    bool failed_{false};
};

}
