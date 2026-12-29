#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <fmt/format.h>

#include "Common/Clock.h"
#include "Common/Macros.h"
#include "Common/SPSCQueue.h"

namespace qt {

enum class LogLevel : uint8_t {
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3,
    Off = 4,
};

struct alignas(kCacheLineSize) LogEntry {
    TimestampNs wall_ns{0};
    LogLevel level{LogLevel::Info};
    uint8_t msg_len{0};
    char tag[14]{};
    char msg[232]{};
};
static_assert(sizeof(LogEntry) == 256, "LogEntry must be 256 bytes (4 cache lines)");
static_assert(std::is_trivially_copyable_v<LogEntry>, "LogEntry must be trivially copyable");

// Lock-free per-thread SPSC async logger.
// Hot path: 0 mutexes, 0 heap allocations, 0 syscalls, never blocks on overflow.
class AsyncLogger {
   public:
    static constexpr std::size_t kThreadQueueCap = 4096;

    struct ThreadChannel {
        SPSCQueue<LogEntry, kThreadQueueCap> queue;
        std::atomic<bool> alive{true};
    };

    static AsyncLogger& instance() noexcept;
    static AsyncLogger& local_instance() noexcept;

    void start(const std::string& file_path = "",
               LogLevel level = LogLevel::Info,
               bool to_console = true,
               int pin_core = -1);

    void stop();

    void set_level(LogLevel level) noexcept { level_.store(static_cast<uint8_t>(level), std::memory_order_relaxed); }
    LogLevel level() const noexcept { return static_cast<LogLevel>(level_.load(std::memory_order_relaxed)); }
    uint64_t dropped_count() const noexcept { return dropped_.load(std::memory_order_relaxed); }

    template <typename... Args>
    inline void log(LogLevel lv, const char* tag, fmt::format_string<Args...> fmt_str, Args&&... args) noexcept {
        if (QT_UNLIKELY(static_cast<uint8_t>(lv) < level_.load(std::memory_order_relaxed))) {
            return;
        }
        LogEntry entry{};
        entry.wall_ns = wall_now_ns();
        entry.level = lv;
        copy_cstr(entry.tag, tag ? tag : "SYS");
        auto res = fmt::format_to_n(entry.msg, sizeof(entry.msg) - 1, fmt_str, std::forward<Args>(args)...);
        const std::size_t len = std::min<std::size_t>(res.size, sizeof(entry.msg) - 1);
        entry.msg[len] = '\0';
        entry.msg_len = static_cast<uint8_t>(len);

        push_entry(entry);
    }

    // Push directly into this logger instance's per-thread SPSC channel (internal host hook).
    void push_local(const LogEntry& entry) noexcept;

    // Drain any buffered messages synchronously (mainly for tests).
    void flush_sync();

   private:
    AsyncLogger() = default;
    ~AsyncLogger() { stop(); }

    static void push_entry(const LogEntry& entry) noexcept;
    ThreadChannel* get_thread_channel();
    void register_channel(const std::shared_ptr<ThreadChannel>& ch);
    void drain_loop();
    std::size_t drain_once();
    void write_entry(const LogEntry& e);

    std::atomic<uint8_t> level_{static_cast<uint8_t>(LogLevel::Info)};
    std::atomic<bool> running_{false};
    std::atomic<uint64_t> dropped_{0};

    std::mutex channels_mtx_;
    std::vector<std::shared_ptr<ThreadChannel>> channels_;

    std::FILE* fp_{nullptr};
    bool to_console_{true};
    int pin_core_{-1};
    std::thread worker_;
};

#define QT_LOG_DEBUG(tag, ...) ::qt::AsyncLogger::instance().log(::qt::LogLevel::Debug, tag, __VA_ARGS__)
#define QT_LOG_INFO(tag, ...)  ::qt::AsyncLogger::instance().log(::qt::LogLevel::Info,  tag, __VA_ARGS__)
#define QT_LOG_WARN(tag, ...)  ::qt::AsyncLogger::instance().log(::qt::LogLevel::Warn,  tag, __VA_ARGS__)
#define QT_LOG_ERROR(tag, ...) ::qt::AsyncLogger::instance().log(::qt::LogLevel::Error, tag, __VA_ARGS__)

}  // namespace qt
