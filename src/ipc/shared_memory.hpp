#pragma once

#include <cstdint>

namespace messenger {

struct SharedRegion;

class SharedMemoryOwner {
   public:
    SharedMemoryOwner() = default;
    ~SharedMemoryOwner();

    SharedMemoryOwner(const SharedMemoryOwner&) = delete;
    SharedMemoryOwner& operator=(const SharedMemoryOwner&) = delete;

    bool create();
    bool slot_has_client(uint32_t idx) const;
    void shutdown();
    SharedRegion* region() { return region_; }

   private:
    bool initialize_region();
    void destroy_initialized_primitives() const;

    int shm_fd_{-1};
    SharedRegion* region_{nullptr};
    bool server_sem_inited_{false};
    uint32_t mutexes_inited_{0};
    uint32_t reply_sems_inited_{0};
    uint32_t inbox_sems_inited_{0};
};

class SharedMemoryClient {
   public:
    SharedMemoryClient() = default;
    ~SharedMemoryClient();

    SharedMemoryClient(const SharedMemoryClient&) = delete;
    SharedMemoryClient& operator=(const SharedMemoryClient&) = delete;

    bool attach();
    bool claim_slot(uint32_t idx) const;
    void detach();
    SharedRegion* region() { return region_; }
    bool is_attached() const { return region_ != nullptr; }

   private:
    int shm_fd_{-1};
    SharedRegion* region_{nullptr};
};

}
