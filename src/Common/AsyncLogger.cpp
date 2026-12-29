#include "Common/AsyncLogger.h"

#include <dlfcn.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>

#include "Common/CpuAffinity.h"

extern "C" __attribute__((visibility("default"))) qt::AsyncLogger* qt_global_async_logger() noexcept {
    return &qt::AsyncLogger::local_instance();
}

extern "C" __attribute__((visibility("default"))) void qt_global_async_logger_push(
    const qt::LogEntry* entry) noexcept {
    if (entry) {
        qt_global_async_logger()->push_local(*entry);
    }
}

namespace qt {

namespace {

struct ThreadChannelHolder {
    std::shared_ptr<AsyncLogger::ThreadChannel> ch;
    explicit ThreadChannelHolder(std::shared_ptr<AsyncLogger::ThreadChannel> c) : ch(std::move(c)) {}
    ~ThreadChannelHolder() {
        if (ch) ch->alive.store(false, std::memory_order_release);
    }
};

const char* level_str(LogLevel lv) noexcept {
    switch (lv) {
        case LogLevel::Debug: return "DBG";
        case LogLevel::Info:  return "INF";
        case LogLevel::Warn:  return "WRN";
        case LogLevel::Error: return "ERR";
        default:              return "OFF";
    }
}

}  // namespace

AsyncLogger& AsyncLogger::local_instance() noexcept {
    static AsyncLogger inst;
    return inst;
}

AsyncLogger& AsyncLogger::instance() noexcept {
    // Resolve host executable's exported singleton once so .so plugins share the same AsyncLogger.
    static AsyncLogger* const host_inst = []() noexcept -> AsyncLogger* {
        using FnGetLogger = AsyncLogger* (*)() noexcept;
        auto fn = reinterpret_cast<FnGetLogger>(::dlsym(RTLD_DEFAULT, "qt_global_async_logger"));
        return fn ? fn() : qt_global_async_logger();
    }();
    return *host_inst;
}

void AsyncLogger::push_entry(const LogEntry& entry) noexcept {
    // Execute thread-local channel registration inside the host binary so dlclose() of plugins is always safe.
    using FnPush = void (*)(const LogEntry*) noexcept;
    static const FnPush host_push = []() noexcept -> FnPush {
        auto fn = reinterpret_cast<FnPush>(::dlsym(RTLD_DEFAULT, "qt_global_async_logger_push"));
        return fn ? fn : &qt_global_async_logger_push;
    }();
    host_push(&entry);
}

void AsyncLogger::push_local(const LogEntry& entry) noexcept {
    auto* ch = get_thread_channel();
    if (QT_UNLIKELY(!ch->queue.try_push(entry))) {
        dropped_.fetch_add(1, std::memory_order_relaxed);
    }
}

AsyncLogger::ThreadChannel* AsyncLogger::get_thread_channel() {
    thread_local std::shared_ptr<ThreadChannel> tls_ch = [this]() {
        auto ch = std::make_shared<ThreadChannel>();
        this->register_channel(ch);
        return ch;
    }();
    thread_local ThreadChannelHolder guard(tls_ch);
    return tls_ch.get();
}

void AsyncLogger::register_channel(const std::shared_ptr<ThreadChannel>& ch) {
    std::lock_guard<std::mutex> lk(channels_mtx_);
    channels_.push_back(ch);
}

void AsyncLogger::start(const std::string& file_path, LogLevel level, bool to_console, int pin_core) {
    stop();
    set_level(level);
    to_console_ = to_console;
    pin_core_ = pin_core;

    if (!file_path.empty()) {
        std::filesystem::path p(file_path);
        if (p.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(p.parent_path(), ec);
        }
        fp_ = std::fopen(file_path.c_str(), "a");
    }

    running_.store(true, std::memory_order_release);
    worker_ = std::thread([this]() { drain_loop(); });
}

void AsyncLogger::stop() {
    bool expected = true;
    if (!running_.compare_exchange_strong(expected, false, std::memory_order_acq_rel)) {
        if (fp_) {
            std::fclose(fp_);
            fp_ = nullptr;
        }
        return;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    drain_once();
    if (fp_) {
        std::fflush(fp_);
        std::fclose(fp_);
        fp_ = nullptr;
    }
    if (to_console_) {
        std::fflush(stdout);
    }
}

void AsyncLogger::flush_sync() {
    drain_once();
    if (fp_) std::fflush(fp_);
    if (to_console_) std::fflush(stdout);
}

void AsyncLogger::drain_loop() {
    set_current_thread_name("qt_logger");
    if (pin_core_ >= 0) {
        pin_current_thread(pin_core_);
    }

    while (running_.load(std::memory_order_acquire)) {
        const std::size_t n = drain_once();
        if (n == 0) {
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        } else {
            if (fp_) std::fflush(fp_);
        }
    }
    drain_once();
}

std::size_t AsyncLogger::drain_once() {
    std::vector<std::shared_ptr<ThreadChannel>> snapshot;
    {
        std::lock_guard<std::mutex> lk(channels_mtx_);
        snapshot = channels_;
    }

    std::size_t total = 0;
    for (auto& ch : snapshot) {
        std::size_t batch = 0;
        while (batch < 1024) {
            LogEntry* e = ch->queue.front();
            if (!e) break;
            write_entry(*e);
            ch->queue.pop();
            ++batch;
            ++total;
        }
    }

    // Reap dead empty channels
    {
        std::lock_guard<std::mutex> lk(channels_mtx_);
        channels_.erase(std::remove_if(channels_.begin(), channels_.end(),
                                       [](const std::shared_ptr<ThreadChannel>& ch) {
                                           return !ch->alive.load(std::memory_order_acquire) && ch->queue.empty();
                                       }),
                        channels_.end());
    }
    return total;
}

void AsyncLogger::write_entry(const LogEntry& e) {
    const time_t sec = static_cast<time_t>(e.wall_ns / 1'000'000'000LL);
    const int64_t usec = (e.wall_ns % 1'000'000'000LL) / 1'000LL;
    struct tm tm_buf {};
    ::localtime_r(&sec, &tm_buf);

    char line[360];
    auto res = fmt::format_to_n(
        line, sizeof(line) - 1, "[{:04d}-{:02d}-{:02d} {:02d}:{:02d}:{:02d}.{:06d}] [{}] [{}] {}\n",
        tm_buf.tm_year + 1900, tm_buf.tm_mon + 1, tm_buf.tm_mday, tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec,
        usec >= 0 ? usec : 0, level_str(e.level), e.tag, std::string_view(e.msg, e.msg_len));
    const std::size_t n = std::min<std::size_t>(res.size, sizeof(line) - 1);

    if (fp_) {
        std::fwrite(line, 1, n, fp_);
    }
    if (to_console_) {
        std::fwrite(line, 1, n, stdout);
    }
}

}  // namespace qt
