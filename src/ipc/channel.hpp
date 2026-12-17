#pragma once

#include <signal.h>

#include "ipc/protocol.hpp"
#include "ipc/shared_memory.hpp"

namespace messenger {

struct CallResult {
    const char* error{nullptr};
    bool fatal{false};

    bool ok() const { return error == nullptr; }
};

enum class ReceiveStatus { Idle, Message, Closed, Broken };

struct ReceiveResult {
    ReceiveStatus status{ReceiveStatus::Idle};
    InboxMessage message{};
};

// One request producer and one inbox consumer. Join the consumer before detach.
class ClientChannel {
   public:
    bool attach();
    CallResult connect(const char* login, const volatile sig_atomic_t* stop);
    CallResult call(const Request& request, uint64_t timeout_ms);
    ReceiveResult receive();
    void wake_receiver();
    void release_slot();
    void detach();
    bool is_attached() const { return memory_.is_attached(); }

   private:
    CallResult wait_reply(RequestType type, uint64_t deadline, const volatile sig_atomic_t* stop);

    SharedMemoryClient memory_;
    SessionHandle handle_{.slot_index = kMaxClients, .generation = 0};
};

}
