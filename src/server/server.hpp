#pragma once

#include <signal.h>

#include "ipc/shared_memory.hpp"
#include "ipc/shared_region.hpp"
#include "ipc/synchronization.hpp"
#include "server/messages.hpp"
#include "server/users.hpp"

namespace messenger {

class Server {
   public:
    Server() = default;
    ~Server();

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    bool start();
    bool run(const volatile sig_atomic_t* stop_flag);
    void shutdown();

   private:
    bool lock_slot(uint32_t idx, SlotMutexGuard& guard);
    bool process_requests();
    ErrorCode handle_request(uint32_t idx, ClientSlot& slot);
    ErrorCode connect_request(uint32_t idx, ClientSlot& slot);
    bool deliver_messages(uint64_t cutoff);

    SharedMemoryOwner shm_;
    UserRegistry users_;
    MessageStore messages_;
    // The server alone owns the association between a slot and a registered user.
    uint32_t slot_users_[kMaxClients]{};
};

}
