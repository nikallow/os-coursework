#include <signal.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "client/cli.hpp"
#include "client/client.hpp"
#include "client/presentation.hpp"
#include "common/signals.hpp"
#include "ipc/validation.hpp"

namespace {

using namespace messenger;

volatile sig_atomic_t g_stop = 0;

void handle_signal(int) { g_stop = 1; }

constexpr char kHelp[] =
    "Commands:\n"
    "  /send <login> <text>             Send an immediate message\n"
    "  /after <seconds>s <login> <text> Schedule a delayed message (0s..86400s)\n"
    "  /help                            Show this help\n"
    "  /quit                            Disconnect and exit\n";

bool read_login(TerminalOutput& output, BoundedLineReader& reader, std::string& login) {
    if (!output.write("Enter login: ")) {
        return false;
    }

    while (!g_stop) {
        const auto input = reader.next_line(&g_stop);

        if (input.status == BoundedLineReader::Status::NeedMore) {
            continue;
        }

        if (input.status != BoundedLineReader::Status::LineReady || input.truncated) {
            return false;
        }

        const size_t first = input.line.find_first_not_of(" \t\r");
        const size_t last = input.line.find_last_not_of(" \t\r");
        login = first == std::string::npos ? "" : input.line.substr(first, last - first + 1);

        return true;
    }

    return false;
}

enum class CommandStatus { Continue, Quit, Error };

CommandStatus write_result(TerminalOutput& output, const std::string& text,
                           CommandStatus status = CommandStatus::Continue) {
    return output.write(text) ? status : CommandStatus::Error;
}

CommandStatus report_call(TerminalOutput& output, const CallResult& result) {
    if (result.ok()) {
        return write_result(output, "[accepted]\n");
    }

    const std::string prefix = result.fatal ? "[fatal] " : "[error] ";
    const auto status = result.fatal ? CommandStatus::Error : CommandStatus::Continue;

    return write_result(output, prefix + result.error + "\n", status);
}

CommandStatus execute_command(Client& client, TerminalOutput& output, const CliCommand& command) {
    switch (command.type) {
        case CliCommandType::Empty:
            return CommandStatus::Continue;
        case CliCommandType::Quit:
            return CommandStatus::Quit;
        case CliCommandType::Help:
            return write_result(output, kHelp);
        case CliCommandType::Invalid:
            return write_result(output, "[error] " + command.error_msg + "\n");
        case CliCommandType::Send:
            return report_call(output, client.send_message(command.recipient, command.text, command.delay_ms));
    }

    return CommandStatus::Error;
}

int run_commands(Client& client, TerminalOutput& output, BoundedLineReader& reader) {
    while (!g_stop && client.is_running()) {
        const auto input = reader.next_line(&g_stop);

        switch (input.status) {
            case BoundedLineReader::Status::NeedMore:
                continue;
            case BoundedLineReader::Status::Stopped:
            case BoundedLineReader::Status::Eof:
                return 0;
            case BoundedLineReader::Status::Error:
                std::fprintf(stderr, "ERROR: stdin read failed: errno=%d\n", input.error);
                return 1;
            case BoundedLineReader::Status::LineReady:
                break;
        }

        const auto status = input.truncated
                                ? write_result(output, "[error] Input line exceeded 1280 bytes and was discarded\n")
                                : execute_command(client, output, parse_cli_line(input.line));

        if (status != CommandStatus::Continue) {
            return status == CommandStatus::Quit ? 0 : 1;
        }
    }

    return 0;
}

}

int main(int argc, char** argv) {
    if (argc != 1 && (argc != 3 || std::strcmp(argv[1], "--login") != 0)) {
        std::fprintf(stderr, "Usage: %s [--login <login>]\n", argv[0]);
        return 2;
    }

    if (!install_signal_handlers(handle_signal)) {
        std::perror("ERROR: sigaction failed");
        return 1;
    }

    TerminalOutput output;
    BoundedLineReader reader;
    std::string login;

    if (argc == 3) {
        login = argv[2];
    } else if (!read_login(output, reader, login)) {
        return 1;
    }

    if (!validate_login(login.c_str()) || std::strlen(login.c_str()) != login.size()) {
        std::fprintf(stderr, "ERROR: invalid login (expected 1..31 chars [A-Za-z0-9_])\n");
        return 2;
    }

    Client client(output);
    std::string error;

    if (!client.connect(login.c_str(), &g_stop, error)) {
        std::fprintf(stderr, "ERROR: connect failed: %s\n", error.c_str());
        return 1;
    }

    const std::string banner = "Connected as '" + login + "'. Type /help.\n";
    const int exit_code = output.write(banner) ? run_commands(client, output, reader) : 1;

    client.shutdown();

    return client.has_failed() || output.failed() ? 1 : exit_code;
}
