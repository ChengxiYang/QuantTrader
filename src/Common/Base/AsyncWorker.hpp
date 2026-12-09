#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>

/*
 * 轻量级 C++17 单线程 FIFO 异步任务执行器（替代 boost::asio::io_context）
 * 支持 start() / post() / stop(drain=true)，析构时自动安全排空并回收线程。
 */
class AsyncWorker {
   public:
    AsyncWorker() : _running(false), _stopping(false) {}

    ~AsyncWorker() { stop(true); }

    AsyncWorker(const AsyncWorker&) = delete;
    AsyncWorker& operator=(const AsyncWorker&) = delete;

    void start() {
        std::lock_guard<std::mutex> lk(_mtx);
        if (_running) return;
        _stopping = false;
        _running = true;
        _thread = std::thread([this]() { runLoop(); });
    }

    void post(std::function<void()> task) {
        if (!task) return;
        {
            std::lock_guard<std::mutex> lk(_mtx);
            if (_stopping) return;
            _queue.push(std::move(task));
        }
        _cv.notify_one();
    }

    void stop(bool drain = true) {
        {
            std::lock_guard<std::mutex> lk(_mtx);
            if (!_running) return;
            _stopping = true;
            if (!drain) {
                std::queue<std::function<void()>> empty;
                std::swap(_queue, empty);
            }
        }
        _cv.notify_all();
        if (_thread.joinable()) {
            _thread.join();
        }
        {
            std::lock_guard<std::mutex> lk(_mtx);
            _running = false;
        }
    }

   private:
    void runLoop() {
        for (;;) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lk(_mtx);
                _cv.wait(lk, [this]() { return _stopping || !_queue.empty(); });
                if (_queue.empty()) {
                    if (_stopping) break;
                    continue;
                }
                task = std::move(_queue.front());
                _queue.pop();
            }
            if (task) task();
        }
    }

   private:
    std::mutex _mtx;
    std::condition_variable _cv;
    std::queue<std::function<void()>> _queue;
    std::thread _thread;
    bool _running;
    bool _stopping;
};
