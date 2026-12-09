#pragma once

#include <cstdlib>
#include <new>
#include <utility>
#include <vector>

/*
 * 轻量级纯 C++17 对象池（替代 boost::pool），采用自由链表复用已分配内存块。
 */
template <typename T>
class ObjectPool {
   public:
    ObjectPool() = default;

    virtual ~ObjectPool() { release(); }

    ObjectPool(const ObjectPool&) = delete;
    ObjectPool& operator=(const ObjectPool&) = delete;

    template <typename... Args>
    T* construct(Args&&... args) {
        void* mem = nullptr;
        if (!_free_list.empty()) {
            mem = _free_list.back();
            _free_list.pop_back();
        } else {
            mem = ::operator new(sizeof(T), std::nothrow);
        }
        if (mem == nullptr) return nullptr;
        return new (mem) T(std::forward<Args>(args)...);
    }

    void destroy(T* pobj) {
        if (pobj == nullptr) return;
        pobj->~T();
        _free_list.push_back(static_cast<void*>(pobj));
    }

    void release() {
        for (void* p : _free_list) {
            ::operator delete(p);
        }
        _free_list.clear();
    }

   private:
    std::vector<void*> _free_list;
};
