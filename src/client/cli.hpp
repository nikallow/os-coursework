#pragma once

#include <signal.h>

#include <cstddef>
#include <cstdint>
#include <string>

#include "ipc/config.hpp"

namespace messenger {

enum class CliCommandType { Send, Quit, Help, Empty, Invalid };

struct CliCommand {
    CliCommandType type{CliCommandType::Invalid};
    std::string recipient;
    uint64_t delay_ms{0};
    std::string text;
    std::string error_msg;
};

CliCommand parse_cli_line(const std::string& line);

class BoundedLineReader {
   public:
    enum class Status { LineReady, NeedMore, Eof, Stopped, Error };

    struct Result {
        Status status{Status::NeedMore};
        std::string line;
        bool truncated{};
        int error{};
    };

    Result next_line(const volatile sig_atomic_t* stop_flag);

   private:
    Result extract_line();

    std::string buffer_;
    bool discarding_{false};
};

}
