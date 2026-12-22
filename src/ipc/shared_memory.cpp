#include "ipc/shared_memory.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <new>

#include "ipc/shared_region.hpp"
#include "ipc/synchronization.hpp"

namespace messenger {

namespace {

class ScopedFd {
   public:
    explicit ScopedFd(int fd) : fd_(fd) {}

    ~ScopedFd() {
        if (fd_ >= 0) {
            close(fd_);
        }
    }

    ScopedFd(const ScopedFd&) = delete;
    ScopedFd& operator=(const ScopedFd&) = delete;

    int get() const { return fd_; }

    int release() {
        const int fd = fd_;
        fd_ = -1;

        return fd;
    }

   private:
    int fd_;
};

void unmap(SharedRegion*& region) {
    if (region != nullptr) {
        if (munmap(region, sizeof(SharedRegion)) != 0) {
            std::perror("WARN: munmap");
        }

        region = nullptr;
    }
}

void close_fd(int& fd) {
    if (fd >= 0) {
        if (close(fd) != 0) {
            std::perror("WARN: close");
        }

        fd = -1;
    }
}

struct flock slot_lock(uint32_t idx) {
    struct flock lock{};
    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    lock.l_start = idx;
    lock.l_len = 1;

    return lock;
}

}

SharedMemoryOwner::~SharedMemoryOwner() { shutdown(); }

bool SharedMemoryOwner::create() {
    shm_fd_ = shm_open(kShmName, O_CREAT | O_EXCL | O_RDWR, 0600);

    if (shm_fd_ < 0) {
        std::perror("shm_open (server)");
        return false;
    }

    struct stat st{};

    if (fstat(shm_fd_, &st) != 0) {
        std::perror("fstat (server)");
        shutdown();
        return false;
    }

    if ((st.st_mode & 0777U) != 0600U) {
        std::fprintf(stderr, "Invalid shared memory permissions\n");
        shutdown();
        return false;
    }

    if (flock(shm_fd_, LOCK_EX | LOCK_NB) != 0) {
        std::perror("flock (server)");
        shutdown();
        return false;
    }

    const int rc = posix_fallocate(shm_fd_, 0, sizeof(SharedRegion));

    if (rc != 0) {
        std::fprintf(stderr, "posix_fallocate: %d\n", rc);
        shutdown();
        return false;
    }

    void* const mapped = mmap(nullptr, sizeof(SharedRegion), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd_, 0);

    if (mapped == MAP_FAILED) {
        std::perror("mmap (server)");
        shutdown();
        return false;
    }

    region_ = new (mapped) SharedRegion{};

    if (!initialize_region()) {
        shutdown();
        return false;
    }

    region_->ready = true;

    if (flock(shm_fd_, LOCK_UN) != 0) {
        std::perror("flock unlock");
        shutdown();
        return false;
    }

    return true;
}

bool SharedMemoryOwner::initialize_region() {
    if (sem_init(&region_->server_notification, 1, 0) != 0) {
        std::perror("sem_init");
        return false;
    }

    server_sem_inited_ = true;

    for (auto& slot : region_->slots) {
        const int rc = init_shared_robust_mutex(slot.mutex);

        if (rc != 0) {
            std::fprintf(stderr, "pthread_mutex_init: %d\n", rc);
            return false;
        }

        ++mutexes_inited_;

        if (sem_init(&slot.reply_sem, 1, 0) != 0) {
            std::perror("sem_init(reply)");
            return false;
        }

        ++reply_sems_inited_;

        if (sem_init(&slot.inbox_sem, 1, 0) != 0) {
            std::perror("sem_init(inbox)");
            return false;
        }

        ++inbox_sems_inited_;
    }

    return true;
}

void SharedMemoryOwner::destroy_initialized_primitives() const {
    for (uint32_t i = inbox_sems_inited_; i > 0; --i) {
        if (sem_destroy(&region_->slots[i - 1].inbox_sem) != 0) {
            std::perror("WARN: sem_destroy(inbox_sem)");
        }
    }

    for (uint32_t i = reply_sems_inited_; i > 0; --i) {
        if (sem_destroy(&region_->slots[i - 1].reply_sem) != 0) {
            std::perror("WARN: sem_destroy(reply_sem)");
        }
    }

    for (uint32_t i = mutexes_inited_; i > 0; --i) {
        const int rc = pthread_mutex_destroy(&region_->slots[i - 1].mutex);

        if (rc != 0) {
            std::fprintf(stderr, "WARN: pthread_mutex_destroy: rc=%d\n", rc);
        }
    }

    if (server_sem_inited_ && sem_destroy(&region_->server_notification) != 0) {
        std::perror("WARN: sem_destroy(server_notification)");
    }
}

bool SharedMemoryOwner::slot_has_client(uint32_t idx) const {
    auto lock = slot_lock(idx);

    while (fcntl(shm_fd_, F_GETLK, &lock) == -1) {
        if (errno == EINTR) {
            continue;
        }

        std::perror("fcntl(F_GETLK)");
        std::_Exit(1);
    }

    return lock.l_type != F_UNLCK;
}

void SharedMemoryOwner::shutdown() {
    if (shm_fd_ < 0) {
        return;
    }

    if (shm_unlink(kShmName) != 0) {
        std::perror("shm_unlink");
    }

    if (region_ != nullptr) {
        if (flock(shm_fd_, LOCK_EX | LOCK_NB) == 0) {
            region_->ready = false;
            destroy_initialized_primitives();
        } else if (errno != EWOULDBLOCK) {
            std::perror("flock (shutdown)");
        }
    }

    unmap(region_);
    close_fd(shm_fd_);
}

SharedMemoryClient::~SharedMemoryClient() { detach(); }

bool SharedMemoryClient::attach() {
    ScopedFd descriptor(shm_open(kShmName, O_RDWR, 0));
    const int fd = descriptor.get();

    if (fd < 0) {
        std::perror("shm_open (client)");
        return false;
    }

    // Check size before LOCK_SH so a client cannot interfere with initialization.
    struct stat st{};

    if (fstat(fd, &st) != 0) {
        std::perror("fstat");
        return false;
    }

    if (st.st_size != static_cast<off_t>(sizeof(SharedRegion)) || st.st_uid != getuid() ||
        (st.st_mode & 0777U) != 0600U || !S_ISREG(st.st_mode)) {
        std::fprintf(stderr, "Invalid shared memory size or permissions\n");
        return false;
    }

    if (flock(fd, LOCK_SH | LOCK_NB) != 0) {
        std::perror("flock (client)");
        return false;
    }

    if (fstat(fd, &st) != 0) {
        std::perror("fstat");
        return false;
    }

    if (st.st_size != static_cast<off_t>(sizeof(SharedRegion))) {
        std::fprintf(stderr, "Invalid shared memory size\n");
        return false;
    }

    void* const mapped = mmap(nullptr, sizeof(SharedRegion), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);

    if (mapped == MAP_FAILED) {
        std::perror("mmap (client)");
        return false;
    }

    auto* const region = static_cast<SharedRegion*>(mapped);

    if (!region->ready) {
        munmap(mapped, sizeof(SharedRegion));
        std::fprintf(stderr, "Server is not ready\n");
        return false;
    }

    shm_fd_ = descriptor.release();
    region_ = region;

    return true;
}

bool SharedMemoryClient::claim_slot(uint32_t idx) const {
    auto lock = slot_lock(idx);

    while (fcntl(shm_fd_, F_SETLK, &lock) == -1) {
        if (errno == EINTR) {
            continue;
        }

        if (errno != EACCES && errno != EAGAIN) {
            std::perror("fcntl(F_SETLK)");
        }

        return false;
    }

    return true;
}

void SharedMemoryClient::detach() {
    unmap(region_);
    close_fd(shm_fd_);
}

}
