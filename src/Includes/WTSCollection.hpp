/*!
 * \file WTSCollection.hpp
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 *
 * \brief Wt集合组件定义文件
 */
#pragma once
#include <algorithm>
#include <deque>
#include <functional>
#include <map>
#include <vector>

#include "FasterDefs.h"
#include "WTSObject.hpp"

NS_WTP_BEGIN

//////////////////////////////////////////////////////////////////////////
// WTSArray

/*
 *	平台数组容器
 *	内部使用vector实现
 *	数据使用WTSObject指针对象
 *	所有WTSObject的派生类都可以使用
 *	用于平台内使用
 */
class WTSArray : public QTObject {
   public:
    /*
     *	数组迭代器
     */
    typedef std::vector<QTObject*>::iterator Iterator;
    typedef std::vector<QTObject*>::const_iterator ConstIterator;

    typedef std::vector<QTObject*>::reverse_iterator ReverseIterator;
    typedef std::vector<QTObject*>::const_reverse_iterator ConstReverseIterator;

    typedef std::function<bool(QTObject*, QTObject*)> SortFunc;

    /*
     *	创建数组对象
     */
    static WTSArray* create() {
        WTSArray* pRet = new WTSArray();
        return pRet;
    }

    /*
     *	读取数组长度
     */
    inline uint32_t size() const { return (uint32_t)_vec.size(); }

    /*
     *	清空数组,并重新分配空间
     *	调用该函数会预先分配长度
     *	预先分配好的数据都是NULL
     */
    void resize(uint32_t _size) {
        if (!_vec.empty()) clear();

        _vec.resize(_size, NULL);
    }

    /*
     *	读取数组指定位置的数据
     *	对比grab接口,at接口只取得数据
     *	不增加数据的引用计数
     *	grab接口读取数据以后,增加引用计数
     */
    inline QTObject* at(uint32_t idx) {
        if (idx < 0 || idx >= _vec.size()) return NULL;

        QTObject* pRet = _vec.at(idx);
        return pRet;
    }

    inline uint32_t idxOf(QTObject* obj) {
        if (obj == NULL) return -1;

        uint32_t idx = 0;
        auto it = _vec.begin();
        for (; it != _vec.end(); it++, idx++) {
            if (obj == (*it)) return idx;
        }

        return -1;
    }

    template <typename T>
    inline T* at(uint32_t idx) {
        if (idx < 0 || idx >= _vec.size()) return NULL;

        QTObject* pRet = _vec.at(idx);
        return static_cast<T*>(pRet);
    }

    /*
     *	[]操作符重载
     *	用法同at函数
     */
    inline QTObject* operator[](uint32_t idx) {
        if (idx < 0 || idx >= _vec.size()) return NULL;

        QTObject* pRet = _vec.at(idx);
        return pRet;
    }

    /*
     *	读取数组指定位置的数据
     *	增加引用计数
     */
    inline QTObject* grab(uint32_t idx) {
        if (idx < 0 || idx >= _vec.size()) return NULL;

        QTObject* pRet = _vec.at(idx);
        if (pRet) pRet->retain();

        return pRet;
    }

    /*
     *	数组末尾追加数据
     *	数据自动增加引用计数
     */
    inline void append(QTObject* obj, bool bAutoRetain = true) {
        if (bAutoRetain && obj) obj->retain();

        _vec.emplace_back(obj);
    }

    /*
     *	设置指定位置的数据
     *	如果该位置已有数据,则释放掉
     *	新数据引用计数增加
     */
    inline void set(uint32_t idx, QTObject* obj, bool bAutoRetain = true) {
        if (idx >= _vec.size() || obj == NULL) return;

        if (bAutoRetain) obj->retain();

        QTObject* oldObj = _vec.at(idx);
        if (oldObj) oldObj->release();

        _vec[idx] = obj;
    }

    inline void append(WTSArray* ay) {
        if (ay == NULL) return;

        _vec.insert(_vec.end(), ay->_vec.begin(), ay->_vec.end());
        ay->_vec.clear();
    }

    /*
     *	数组清空
     *	数组内所有数据释放引用
     */
    void clear() {
        {
            std::vector<QTObject*>::iterator it = _vec.begin();
            for (; it != _vec.end(); it++) {
                QTObject* obj = (*it);
                if (obj) obj->release();
            }
        }

        _vec.clear();
    }

    /*
     *	释放数组对象,用法如WTSObject
     *	不同的是,如果引用计数为1时
     *	释放所有数据
     */

    virtual void release() {
        if (m_uRefs == 0) return;

        try {
            m_uRefs--;
            if (m_uRefs == 0) {
                clear();
                delete this;
            }
        } catch (...) {
        }
    }

    /*
     *	取得数组对象起始位置的迭代器
     */
    inline Iterator begin() { return _vec.begin(); }

    inline ConstIterator begin() const { return _vec.begin(); }

    inline ReverseIterator rbegin() { return _vec.rbegin(); }

    inline ConstReverseIterator rbegin() const { return _vec.rbegin(); }

    /*
     *	取得数组对象末尾位置的迭代器
     */
    inline Iterator end() { return _vec.end(); }

    inline ConstIterator end() const { return _vec.end(); }

    inline ReverseIterator rend() { return _vec.rend(); }

    inline ConstReverseIterator rend() const { return _vec.rend(); }

    inline void sort(SortFunc func) { std::sort(_vec.begin(), _vec.end(), func); }

   protected:
    WTSArray() : _holding(false) {}
    virtual ~WTSArray() {}

    std::vector<QTObject*> _vec;
    std::atomic<bool> _holding;
};

/*
 *	map容器
 *	内部采用std:map实现
 *	模版类型为key类型
 *	数据使用WTSObject指针对象
 *	所有WTSObject的派生类都适用
 */
template <class T>
class WTSMap : public QTObject {
   public:
    /*
     *	容器迭代器的定义
     */
    typedef typename std::map<T, QTObject*> _MyType;
    typedef typename _MyType::iterator Iterator;
    typedef typename _MyType::const_iterator ConstIterator;
    typedef typename _MyType::reverse_iterator ReverseIterator;
    typedef typename _MyType::const_reverse_iterator ConstReverseIterator;

    /*
     *	创建map容器
     */
    static WTSMap<T>* create() {
        WTSMap<T>* pRet = new WTSMap<T>();
        return pRet;
    }

    /*
     *	返回map容器的大小
     */
    inline uint32_t size() const { return (uint32_t)_map.size(); }

    /*
     *	读取指定key对应的数据
     *	不增加数据的引用计数
     *	没有则返回NULL
     */
    inline QTObject* get(const T& _key) {
        Iterator it = _map.find(_key);
        if (it == _map.end()) return NULL;

        QTObject* pRet = it->second;
        return pRet;
    }

    /*
     *	[]操作符重载
     *	用法同get函数
     */
    inline QTObject* operator[](const T& _key) {
        Iterator it = _map.find(_key);
        if (it == _map.end()) return NULL;

        QTObject* pRet = it->second;
        return pRet;
    }

    /*
     *	读取指定key对应的数据
     *	增加数据的引用计数
     *	没有则返回NULL
     */
    inline QTObject* grab(const T& _key) {
        Iterator it = _map.find(_key);
        if (it == _map.end()) return NULL;

        QTObject* pRet = it->second;
        if (pRet) pRet->retain();

        return pRet;
    }

    /*
     *	新增一个数据,并增加数据引用计数
     *	如果key存在,则将原有数据释放
     */
    inline void add(T _key, QTObject* obj, bool bAutoRetain = true) {
        if (bAutoRetain && obj) obj->retain();

        QTObject* pOldObj = NULL;
        Iterator it = _map.find(_key);
        if (it != _map.end()) {
            pOldObj = it->second;
        }

        _map[_key] = obj;

        if (pOldObj) pOldObj->release();
    }

    /*
     *	根据key删除一个数据
     *	如果key存在,则对应数据引用计数-1
     */
    inline void remove(T _key) {
        Iterator it = _map.find(_key);
        if (it != _map.end()) {
            QTObject* obj = it->second;
            _map.erase(it);
            if (obj) obj->release();
        }
    }

    /*
     *	获取容器起始位置的迭代器
     */
    Iterator begin() { return _map.begin(); }

    ConstIterator begin() const { return _map.begin(); }

    /*
     *	获取容易末尾位置的迭代器
     */
    Iterator end() { return _map.end(); }

    ConstIterator end() const { return _map.end(); }

    /*
     *	获取容器起始位置的迭代器
     */
    ReverseIterator rbegin() { return _map.rbegin(); }

    ConstReverseIterator rbegin() const { return _map.rbegin(); }

    /*
     *	获取容易末尾位置的迭代器
     */
    ReverseIterator rend() { return _map.rend(); }

    ConstReverseIterator rend() const { return _map.rend(); }

    inline Iterator find(const T& key) { return _map.find(key); }

    inline ConstIterator find(const T& key) const { return _map.find(key); }

    inline void erase(ConstIterator it) { _map.erase(it); }

    inline void erase(Iterator it) { _map.erase(it); }

    inline void erase(T key) { _map.erase(key); }

    Iterator lower_bound(const T& key) { return _map.lower_bound(key); }

    ConstIterator lower_bound(const T& key) const { return _map.lower_bound(key); }

    Iterator upper_bound(const T& key) { return _map.upper_bound(key); }

    ConstIterator upper_bound(const T& key) const { return _map.upper_bound(key); }

    inline QTObject* last() {
        if (_map.empty()) return NULL;

        return _map.rbegin()->second;
    }

    /*
     *	清空容器
     *	容器内所有数据引用计数-1
     */
    void clear() {
        Iterator it = _map.begin();
        for (; it != _map.end(); it++) {
            it->second->release();
        }
        _map.clear();
    }

    /*
     *	释放容器对象
     *	如果容器引用计数为1,则清空所有数据
     */
    virtual void release() {
        if (m_uRefs == 0) return;

        try {
            m_uRefs--;
            if (m_uRefs == 0) {
                clear();
                delete this;
            }
        } catch (...) {
        }
    }

   protected:
    WTSMap() {}
    ~WTSMap() {}

    std::map<T, QTObject*> _map;
};

/*
 *	map容器
 *	内部采用std:map实现
 *	模版类型为key类型
 *	数据使用WTSObject指针对象
 *	所有WTSObject的派生类都适用
 */
template <typename T, class Hash = std::hash<T>>
class WTSHashMap : public QTObject {
   protected:
    WTSHashMap() {}
    virtual ~WTSHashMap() {}

    // std::unordered_map<T, WTSObject*>	_map;
    wt_hashmap<T, QTObject*, Hash> _map;

   public:
    /*
     *	容器迭代器的定义
     */
    typedef wt_hashmap<T, QTObject*, Hash> _MyType;
    typedef typename _MyType::const_iterator ConstIterator;

    /*
     *	创建map容器
     */
    static WTSHashMap<T, Hash>* create() noexcept {
        WTSHashMap<T, Hash>* pRet = new WTSHashMap<T, Hash>();
        return pRet;
    }

    /*
     *	返回map容器的大小
     */
    inline uint32_t size() const noexcept { return (uint32_t)_map.size(); }

    /*
     *	读取指定key对应的数据
     *	不增加数据的引用计数
     *	没有则返回NULL
     */
    inline QTObject* get(const T& _key) noexcept {
        auto it = _map.find(_key);
        if (it == _map.end()) return NULL;

        QTObject* pRet = it->second;
        return pRet;
    }

    /*
     *	读取指定key对应的数据
     *	增加数据的引用计数
     *	没有则返回NULL
     */
    inline QTObject* grab(const T& _key) noexcept {
        auto it = _map.find(_key);
        if (it == _map.end()) return NULL;

        QTObject* pRet = it->second;
        pRet->retain();
        return pRet;
    }

    /*
     *	新增一个数据,并增加数据引用计数
     *	如果key存在,则将原有数据释放
     */
    inline void add(const T& _key, QTObject* obj, bool bAutoRetain = true) noexcept {
        if (bAutoRetain && obj) obj->retain();

        QTObject* pOldObj = NULL;
        auto it = _map.find(_key);
        if (it != _map.end()) {
            pOldObj = it->second;
        }

        _map[_key] = obj;

        if (pOldObj) pOldObj->release();
    }

    /*
     *	根据key删除一个数据
     *	如果key存在,则对应数据引用计数-1
     */
    inline void remove(const T& _key) noexcept {
        auto it = _map.find(_key);
        if (it != _map.end()) {
            QTObject* obj = it->second;
            _map.erase(it);
            if (obj) obj->release();
        }
    }

    /*
     *	获取容器起始位置的迭代器
     */
    inline ConstIterator begin() const noexcept { return _map.begin(); }

    /*
     *	获取容易末尾位置的迭代器
     */
    inline ConstIterator end() const noexcept { return _map.end(); }

    inline ConstIterator find(const T& key) const noexcept { return _map.find(key); }

    /*
     *	清空容器
     *	容器内所有数据引用计数-1
     */
    inline void clear() noexcept {
        ConstIterator it = _map.begin();
        for (; it != _map.end(); it++) {
            it->second->release();
        }
        _map.clear();
    }

    /*
     *	释放容器对象
     *	如果容器引用计数为1,则清空所有数据
     */
    virtual void release() {
        if (m_uRefs == 0) return;

        try {
            m_uRefs--;
            if (m_uRefs == 0) {
                clear();
                delete this;
            }
        } catch (...) {
        }
    }
};

//////////////////////////////////////////////////////////////////////////
// WTSQueue
class WTSQueue : public QTObject {
   public:
    typedef std::deque<QTObject*>::iterator Iterator;
    typedef std::deque<QTObject*>::const_iterator ConstIterator;

    static WTSQueue* create() {
        WTSQueue* pRet = new WTSQueue();
        return pRet;
    }

    void pop() { _queue.pop_front(); }

    void push(QTObject* obj, bool bAutoRetain = true) {
        if (obj && bAutoRetain) obj->retain();

        _queue.emplace_back(obj);
    }

    QTObject* front(bool bRetain = true) {
        if (_queue.empty()) return NULL;

        QTObject* obj = _queue.front();
        if (bRetain) obj->retain();

        return obj;
    }

    QTObject* back(bool bRetain = true) {
        if (_queue.empty()) return NULL;

        QTObject* obj = _queue.back();
        if (bRetain) obj->retain();

        return obj;
    }

    uint32_t size() const { return (uint32_t)_queue.size(); }

    bool empty() const { return _queue.empty(); }

    void release() {
        if (m_uRefs == 0) return;

        try {
            m_uRefs--;
            if (m_uRefs == 0) {
                clear();
                delete this;
            }
        } catch (...) {
        }
    }

    void clear() {
        Iterator it = begin();
        for (; it != end(); it++) {
            (*it)->release();
        }
        _queue.clear();
    }

    /*
     *	取得数组对象起始位置的迭代器
     */
    Iterator begin() { return _queue.begin(); }

    ConstIterator begin() const { return _queue.begin(); }

    void swap(WTSQueue* right) { _queue.swap(right->_queue); }

    /*
     *	取得数组对象末尾位置的迭代器
     */
    Iterator end() { return _queue.end(); }

    ConstIterator end() const { return _queue.end(); }

   protected:
    WTSQueue() {}
    virtual ~WTSQueue() {}

    std::deque<QTObject*> _queue;
};

NS_WTP_END