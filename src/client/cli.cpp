#include "client/cli.hpp"

#include <poll.h>
#include <unistd.h>

#include <cerrno>
#include <charconv>
#include <cstring>

#include "ipc/validation.hpp"

namespace messenger {

namespace {

std::string read_token(const std::string& line, size_t& pos) {
    pos = line.find_first_not_of(" \t\r", pos);

    if (pos == std::string::npos) {
        pos = line.size();
        return {};
    }

    const size_t start = pos;
    pos = line.find_first_of(" \t\r", start);

    if (pos == std::string::npos) {
        pos = line.size();
    }

    return line.substr(start, pos - start);
}

bool parse_delay_seconds_token(const std::string& token, uint64_t& delay_ms) {
    if (token.size() < 2 || token.back() != 's') {
        return false;
    }

    const char* const end = token.data() + token.size() - 1;
    uint64_t seconds = 0;
    const auto result = std::from_chars(token.data(), end, seconds);

    if (result.ec != std::errc{} || result.ptr != end || seconds > kMaxDelayMs / 1000) {
        return false;
    }

    delay_ms = seconds * 1000;

    return true;
}

CliCommand invalid(const char* message) {
    CliCommand command{};
    command.error_msg = message;

    return command;
}

}

CliCommand parse_cli_line(const std::string& line) {
    size_t pos = 0;
    const std::string op = read_token(line, pos);
    CliCommand command{};

    if (op.empty()) {
        command.type = CliCommandType::Empty;

        return command;
    }

    if (op == "/quit" || op == "/help") {
        if (!read_token(line, pos).empty()) {
            return invalid(op == "/quit" ? "Usage: /quit" : "Usage: /help");
        }

        command.type = op == "/quit" ? CliCommandType::Quit : CliCommandType::Help;

        return command;
    }

    const bool scheduled = op == "/after";

    if (op != "/send" && !scheduled) {
        return invalid("Unknown command (use /help)");
    }

    if (scheduled && !parse_delay_seconds_token(read_token(line, pos), command.delay_ms)) {
        return invalid("Invalid delay (expected <seconds>s in range 0s..86400s)");
    }

    command.recipient = read_token(line, pos);

    if (!validate_login(command.recipient.c_str()) ||
        std::strlen(command.recipient.c_str()) != command.recipient.size()) {
        return invalid("Invalid recipient login (expected 1..31 chars [A-Za-z0-9_])");
    }

    const size_t start = line.find_first_not_of(" \t\r", pos);
    size_t end = line.size();

    while (end > 0 && line[end - 1] == '\r') {
        --end;
    }

    if (start == std::string::npos || start >= end) {
        return invalid("Message text must not be empty");
    }

    if (end - start > kMaxMessageSize) {
        return invalid("Message text exceeds 1024 bytes");
    }

    command.type = CliCommandType::Send;
    command.text = line.substr(start, end - start);

    return command;
}

BoundedLineReader::Result BoundedLineReader::extract_line() {
    const size_t end = buffer_.find('\n');

    if (end == std::string::npos) {
        if (discarding_ || buffer_.size() > kCliMaxLineBytes) {
            buffer_.clear();
            discarding_ = true;
        }

        return {};
    }

    const bool truncated = discarding_ || end > kCliMaxLineBytes;
    Result result{.status = Status::LineReady,
                  .line = truncated ? std::string{} : buffer_.substr(0, end),
                  .truncated = truncated};

    buffer_.erase(0, end + 1);
    discarding_ = false;

    return result;
}

BoundedLineReader::Result BoundedLineReader::next_line(const volatile sig_atomic_t* stop_flag) {
    if (*stop_flag != 0) {
        return {.status = Status::Stopped, .line = {}, .truncated = false, .error = 0};
    }

    const auto buffered = extract_line();

    if (buffered.status == Status::LineReady) {
        return buffered;
    }

    pollfd descriptor{.fd = STDIN_FILENO, .events = POLLIN, .revents = 0};
    const int ready = poll(&descriptor, 1, 100);

    if (ready == 0 || (ready < 0 && errno == EINTR)) {
        return {};
    }

    if (ready < 0) {
        return {.status = Status::Error, .line = {}, .truncated = false, .error = errno};
    }

    if (descriptor.revents & (POLLERR | POLLNVAL)) {
        return {.status = Status::Error, .line = {}, .truncated = false, .error = EIO};
    }

    char data[4096];
    const ssize_t count = read(STDIN_FILENO, data, sizeof(data));

    if (count < 0) {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
            return {};
        }

        return {.status = Status::Error, .line = {}, .truncated = false, .error = errno};
    }

    if (count == 0) {
        if (discarding_ || !buffer_.empty()) {
            buffer_.push_back('\n');
            return extract_line();
        }

        return {.status = Status::Eof, .line = {}, .truncated = false, .error = 0};
    }

    buffer_.append(data, count);

    return extract_line();
}

}
