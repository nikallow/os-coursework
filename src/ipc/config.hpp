#pragma once

#include <cstddef>
#include <cstdint>

namespace messenger {

constexpr char kShmName[] = "/os-coursework";

constexpr uint32_t kMaxClients = 32U;
constexpr uint32_t kMaxUsers = 128U;
constexpr size_t kLoginSize = 32U;
constexpr uint32_t kMaxMessageSize = 1024U;
constexpr uint32_t kInboxCapacity = 32U;
constexpr uint32_t kMaxPendingMessages = 1024U;
constexpr uint64_t kMaxDelayMs = 86'400'000ULL;
constexpr size_t kCliMaxLineBytes = 1280U;

constexpr uint64_t kServerPollMs = 100;
constexpr uint64_t kRequestTimeoutMs = 2000;
constexpr uint64_t kDisconnectTimeoutMs = 500;
constexpr uint64_t kInboxPollMs = 100;
constexpr uint64_t kLockTimeoutMs = 50;

}
