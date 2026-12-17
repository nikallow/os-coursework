#pragma once

#include <pthread.h>
#include <signal.h>

#include <string>

#include "client/presentation.hpp"
#include "ipc/channel.hpp"

namespace messenger {

class Client {
   public:
    explicit Client(TerminalOutput& output) : output_(output) {}
    ~Client();

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    bool connect(const char* login, const volatile sig_atomic_t* stop_flag, std::string& error);
    CallResult send_message(const std::string& recipient, const std::string& text, uint64_t delay_ms);
    bool is_running() const;
    bool has_failed() const;
    void shutdown();

   private:
    enum class State { Stopped, Running, Broken };

    static void* receiver_entry(void* arg);
    void receiver_loop();
    void set_state(State state);
    State state() const;
    bool start_receiver(std::string& error);
    void stop_receiver();
    void disconnect();

    TerminalOutput& output_;
    ClientChannel channel_;

    mutable pthread_mutex_t state_mutex_ = PTHREAD_MUTEX_INITIALIZER;
    State state_{State::Stopped};
    pthread_t receiver_thread_{};
    bool receiver_started_{false};
};

}
