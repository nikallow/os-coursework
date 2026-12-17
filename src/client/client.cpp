#include "client/client.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace messenger {

namespace {

void lock_local_mutex(pthread_mutex_t& mutex) {
    const int rc = pthread_mutex_lock(&mutex);

    if (rc != 0) {
        std::fprintf(stderr, "FATAL: local pthread_mutex_lock failed: rc=%d\n", rc);
        std::_Exit(1);
    }
}

void unlock_local_mutex(pthread_mutex_t& mutex) {
    const int rc = pthread_mutex_unlock(&mutex);

    if (rc != 0) {
        std::fprintf(stderr, "FATAL: local pthread_mutex_unlock failed: rc=%d\n", rc);
        std::_Exit(1);
    }
}

}

Client::~Client() {
    shutdown();
    pthread_mutex_destroy(&state_mutex_);
}

void Client::set_state(State state) {
    lock_local_mutex(state_mutex_);

    if (state_ != State::Broken) {
        state_ = state;
    }

    unlock_local_mutex(state_mutex_);
}

Client::State Client::state() const {
    lock_local_mutex(state_mutex_);

    const State result = state_;

    unlock_local_mutex(state_mutex_);

    return result;
}

bool Client::is_running() const { return state() == State::Running; }

bool Client::has_failed() const {
    return state() == State::Broken;
}

bool Client::connect(const char* login, const volatile sig_atomic_t* stop_flag, std::string& error) {
    if (channel_.is_attached()) {
        error = "Client is already connected";
        return false;
    }

    if (!channel_.attach()) {
        error = "Cannot open shared memory";
        return false;
    }

    const auto result = channel_.connect(login, stop_flag);

    if (!result.ok()) {
        error = result.error;
        channel_.release_slot();
        channel_.detach();
        return false;
    }

    state_ = State::Running;

    if (!start_receiver(error)) {
        shutdown();
        return false;
    }

    return true;
}

bool Client::start_receiver(std::string& error) {
    sigset_t block_set{};
    sigset_t old_set{};
    sigemptyset(&block_set);
    sigaddset(&block_set, SIGINT);
    sigaddset(&block_set, SIGTERM);

    const int mask_rc = pthread_sigmask(SIG_BLOCK, &block_set, &old_set);

    if (mask_rc != 0) {
        error = "pthread_sigmask failed: " + std::string(std::strerror(mask_rc));
        return false;
    }

    const int create_rc = pthread_create(&receiver_thread_, nullptr, &Client::receiver_entry, this);
    const int unmask_rc = pthread_sigmask(SIG_SETMASK, &old_set, nullptr);

    if (create_rc != 0) {
        error = "pthread_create failed: " + std::string(std::strerror(create_rc));
        return false;
    }

    receiver_started_ = true;

    if (unmask_rc != 0) {
        error = "pthread_sigmask restore failed: " + std::string(std::strerror(unmask_rc));
        return false;
    }

    return true;
}

CallResult Client::send_message(const std::string& recipient, const std::string& text, uint64_t delay_ms) {
    if (!is_running()) {
        return {.error = "IPC channel broken", .fatal = true};
    }

    if (recipient.empty() || recipient.size() >= kLoginSize || text.empty() || text.size() > kMaxMessageSize) {
        return {.error = "Invalid argument"};
    }

    Request request{};
    request.type = RequestType::Send;
    std::memcpy(request.recipient, recipient.data(), recipient.size());
    request.delay_ms = delay_ms;
    request.text_size = text.size();
    std::memcpy(request.text, text.data(), text.size());

    const auto result = channel_.call(request, kRequestTimeoutMs);

    if (result.fatal) {
        set_state(State::Broken);
    }

    return result;
}

void* Client::receiver_entry(void* arg) {
    static_cast<Client*>(arg)->receiver_loop();

    return nullptr;
}

void Client::receiver_loop() {
    while (is_running()) {
        const auto result = channel_.receive();

        switch (result.status) {
            case ReceiveStatus::Idle:
                continue;
            case ReceiveStatus::Closed:
                set_state(State::Stopped);
                return;
            case ReceiveStatus::Broken:
                set_state(State::Broken);
                return;
            case ReceiveStatus::Message:
                break;
        }

        if (!output_.write_message(result.message)) {
            set_state(State::Stopped);
            return;
        }
    }
}

void Client::disconnect() {
    Request request{};
    request.type = RequestType::Disconnect;

    const auto result = channel_.call(request, kDisconnectTimeoutMs);

    if (result.fatal) {
        set_state(State::Broken);
    }
}

void Client::stop_receiver() {
    set_state(State::Stopped);

    if (!receiver_started_) {
        return;
    }

    channel_.wake_receiver();
    const int error = pthread_join(receiver_thread_, nullptr);

    if (error != 0) {
        std::fprintf(stderr, "FATAL: pthread_join(receiver) failed: rc=%d\n", error);
        std::_Exit(1);
    }

    receiver_started_ = false;
}

void Client::shutdown() {
    if (!channel_.is_attached()) {
        return;
    }

    if (is_running()) {
        disconnect();
    }

    stop_receiver();

    channel_.release_slot();
    channel_.detach();
}

}
