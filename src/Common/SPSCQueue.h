#pragma once

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

#include "Common/CpuAffinity.h"
#include "Common/Macros.h"

namespace qt {

// Lock-free Single-Producer Single-Consumer bounded ring buffer.
// - Power-of-2 capacity for branchless bitmask indexing.
// - Separate 64B cache lines for producer and consumer cursors + shadow caches (zero false sharing).
// - Contiguous 64B-aligned backing buffer allocated once at construction (zero runtime allocations).
template <typename T, std::size_t Capacity>
class SPSCQueue {
    static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0,
                  "SPSCQueue Capacity must be a power of 2 >= 2");
    static_assert(std::is_nothrow_destructible_v<T>, "T must be nothrow destructible");

    static constexpr std::size_t kMask = Capacity - 1;

    struct AlignedDeleter {
        void operator()(void* ptr) const noexcept { std::free(ptr); }
    };

   public:
    SPSCQueue() {
        const std::size_t elem_size = sizeof(T);
        const std::size_t align = std::max<std::size_t>(kCacheLineSize, alignof(T));
        const std::size_t total_bytes = ((Capacity * elem_size + align - 1) / align) * align;
        void* raw = std::aligned_alloc(align, total_bytes);
        if (!raw) {
            throw std::bad_alloc();
        }
        storage_.reset(raw);
        slots_ = static_cast<T*>(raw);
    }

    ~SPSCQueue() {
        if constexpr (!std::is_trivially_destructible_v<T>) {
            while (front() != nullptr) {
                pop();
            }
        }
    }

    SPSCQueue(const SPSCQueue&) = delete;
    SPSCQueue& operator=(const SPSCQueue&) = delete;
    SPSCQueue(SPSCQueue&&) = delete;
    SPSCQueue& operator=(SPSCQueue&&) = delete;

    // Producer-only: construct element in-place if space available.
    template <typename... Args>
    QT_FORCE_INLINE bool try_emplace(Args&&... args) noexcept(
        std::is_nothrow_constructible_v<T, Args...>) {
        const std::size_t write = write_idx_.load(std::memory_order_relaxed);
        const std::size_t next = write + 1;
        if (QT_UNLIKELY(next - read_idx_cache_ > Capacity)) {
            read_idx_cache_ = read_idx_.load(std::memory_order_acquire);
            if (QT_UNLIKELY(next - read_idx_cache_ > Capacity)) {
                return false;
            }
        }
        ::new (&slots_[write & kMask]) T(std::forward<Args>(args)...);
        write_idx_.store(next, std::memory_order_release);
        return true;
    }

    // Producer-only: push copy/move if space available.
    QT_FORCE_INLINE bool try_push(const T& v) noexcept(std::is_nothrow_copy_constructible_v<T>) {
        return try_emplace(v);
    }

    QT_FORCE_INLINE bool try_push(T&& v) noexcept(std::is_nothrow_move_constructible_v<T>) {
        return try_emplace(std::move(v));
    }

    // Producer-only: spin with PAUSE until slot available (only for bounded non-deadlocking paths).
    template <typename... Args>
    void emplace_spin(Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args...>) {
        while (!try_emplace(std::forward<Args>(args)...)) {
            cpu_relax();
        }
    }

    // Consumer-only: zero-copy pointer to head element, or nullptr if empty.
    QT_FORCE_INLINE T* front() noexcept {
        const std::size_t read = read_idx_.load(std::memory_order_relaxed);
        if (read == write_idx_cache_) {
            write_idx_cache_ = write_idx_.load(std::memory_order_acquire);
            if (read == write_idx_cache_) {
                return nullptr;
            }
        }
        return &slots_[read & kMask];
    }

    // Consumer-only: release head element after reading via front().
    QT_FORCE_INLINE void pop() noexcept {
        const std::size_t read = read_idx_.load(std::memory_order_relaxed);
        if constexpr (!std::is_trivially_destructible_v<T>) {
            slots_[read & kMask].~T();
        }
        read_idx_.store(read + 1, std::memory_order_release);
    }

    // Consumer-only: copy/move pop convenience.
    QT_FORCE_INLINE bool try_pop(T& out) noexcept(std::is_nothrow_move_assignable_v<T>) {
        T* elem = front();
        if (!elem) return false;
        out = std::move(*elem);
        pop();
        return true;
    }

    std::size_t size_approx() const noexcept {
        const std::size_t w = write_idx_.load(std::memory_order_acquire);
        const std::size_t r = read_idx_.load(std::memory_order_acquire);
        return w - r;
    }

    bool empty() const noexcept { return size_approx() == 0; }
    static constexpr std::size_t capacity() noexcept { return Capacity; }

   private:
    std::unique_ptr<void, AlignedDeleter> storage_;
    T* slots_{nullptr};

    alignas(kCacheLineSize) std::atomic<std::size_t> write_idx_{0};
    std::size_t read_idx_cache_{0};

    alignas(kCacheLineSize) std::atomic<std::size_t> read_idx_{0};
    std::size_t write_idx_cache_{0};
};

}  // namespace qt
