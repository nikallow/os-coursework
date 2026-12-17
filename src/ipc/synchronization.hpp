#pragma once

#include <pthread.h>
#include <semaphore.h>
#include <time.h>

#include <cstdint>

namespace messenger {

struct ClientSlot;

uint64_t now_ms();
timespec to_timespec(uint64_t ms);

class SlotMutexGuard {
   public:
    SlotMutexGuard() = default;
    ~SlotMutexGuard();

    SlotMutexGuard(const SlotMutexGuard&) = delete;
    SlotMutexGuard& operator=(const SlotMutexGuard&) = delete;

    int try_lock(ClientSlot& slot);
    int lock_until(ClientSlot& slot, uint64_t deadline);
    void unlock();

   private:
    int record_lock(ClientSlot& slot, int rc);

    pthread_mutex_t* mutex_{nullptr};
};

bool sem_drain(sem_t& sem);
bool sem_wait_until(sem_t& sem, uint64_t deadline);
void notify(sem_t& sem);
int init_shared_robust_mutex(pthread_mutex_t& mutex);

}
