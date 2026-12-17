#include "ipc/synchronization.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ipc/shared_region.hpp"

namespace messenger {

uint64_t now_ms() {
    timespec ts{};

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        std::perror("clock_gettime");
        std::_Exit(1);
    }

    return static_cast<uint64_t>(ts.tv_sec) * 1000 + static_cast<uint64_t>(ts.tv_nsec) / 1'000'000;
}

timespec to_timespec(uint64_t ms) {
    return {.tv_sec = static_cast<time_t>(ms / 1000), .tv_nsec = static_cast<long>(ms % 1000 * 1'000'000)};
}

SlotMutexGuard::~SlotMutexGuard() { unlock(); }

int SlotMutexGuard::record_lock(ClientSlot& slot, int rc) {
    if (rc == 0 || rc == EOWNERDEAD) {
        mutex_ = &slot.mutex;
    }

    if (rc == EOWNERDEAD) {
        // A dead owner may have interrupted a write. Invalidate the slot before using it again.
        reset_slot_data(slot);
        slot.state = SlotState::Broken;

        const int error = pthread_mutex_consistent(mutex_);

        if (error != 0) {
            std::fprintf(stderr, "pthread_mutex_consistent: %d\n", error);
            std::_Exit(1);
        }
    }

    if (rc != 0 && rc != EOWNERDEAD && rc != EBUSY && rc != ETIMEDOUT) {
        std::fprintf(stderr, "pthread_mutex_lock: %s\n", std::strerror(rc));
    }

    return rc;
}

int SlotMutexGuard::try_lock(ClientSlot& slot) {
    return record_lock(slot, pthread_mutex_trylock(&slot.mutex));
}

int SlotMutexGuard::lock_until(ClientSlot& slot, uint64_t deadline) {
    const timespec ts = to_timespec(deadline);

    return record_lock(slot, pthread_mutex_clocklock(&slot.mutex, CLOCK_MONOTONIC, &ts));
}

void SlotMutexGuard::unlock() {
    if (mutex_ == nullptr) {
        return;
    }

    const int rc = pthread_mutex_unlock(mutex_);
    mutex_ = nullptr;

    if (rc != 0) {
        std::fprintf(stderr, "pthread_mutex_unlock: %d\n", rc);
        std::_Exit(1);
    }
}

bool sem_drain(sem_t& sem) {
    for (unsigned count = 0; count < 32;) {
        if (sem_trywait(&sem) == 0) {
            ++count;
            continue;
        }

        if (errno == EINTR) {
            continue;
        }

        if (errno == EAGAIN) {
            return true;
        }

        std::perror("sem_trywait");
        return false;
    }

    return true;
}

bool sem_wait_until(sem_t& sem, uint64_t deadline) {
    const timespec ts = to_timespec(deadline);

    while (sem_clockwait(&sem, CLOCK_MONOTONIC, &ts) != 0) {
        if (errno == EINTR) {
            continue;
        }

        if (errno == ETIMEDOUT) {
            return true;
        }

        std::perror("sem_clockwait");
        return false;
    }

    return true;
}

void notify(sem_t& sem) {
    if (sem_post(&sem) != 0) {
        std::perror("sem_post");
    }
}

int init_shared_robust_mutex(pthread_mutex_t& mutex) {
    pthread_mutexattr_t attr{};
    int rc = pthread_mutexattr_init(&attr);

    if (rc != 0) {
        return rc;
    }

    rc = pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);

    if (rc == 0) {
        rc = pthread_mutexattr_setrobust(&attr, PTHREAD_MUTEX_ROBUST);
    }

    if (rc == 0) {
        rc = pthread_mutex_init(&mutex, &attr);
    }

    const int destroy_rc = pthread_mutexattr_destroy(&attr);

    if (rc == 0 && destroy_rc != 0) {
        pthread_mutex_destroy(&mutex);
        return destroy_rc;
    }

    return rc;
}

}
