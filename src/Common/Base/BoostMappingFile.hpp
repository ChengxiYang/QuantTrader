#pragma once

#include <cstddef>
#include <fcntl.h>
#include <filesystem>
#include <memory>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/*
 * Linux POSIX mmap 内存映射文件封装（零 Boost 依赖，保持原 BoostMappingFile 接口兼容）
 */
class BoostMappingFile {
   public:
    BoostMappingFile() : _fd(-1), _addr(nullptr), _size(0) {}

    ~BoostMappingFile() { close(); }

    BoostMappingFile(const BoostMappingFile&) = delete;
    BoostMappingFile& operator=(const BoostMappingFile&) = delete;

    void close() {
        if (_addr != nullptr && _size > 0) {
            ::munmap(_addr, _size);
        }
        if (_fd >= 0) {
            ::close(_fd);
        }
        _addr = nullptr;
        _size = 0;
        _fd = -1;
    }

    void sync() {
        if (_addr != nullptr && _size > 0) {
            ::msync(_addr, _size, MS_SYNC);
        }
    }

    void* addr() { return _addr; }

    size_t size() const { return _size; }

    bool map(const char* filename, int mode = O_RDWR, int mapmode = PROT_READ | PROT_WRITE, bool zeroother = true) {
        (void)zeroother;
        close();

        std::error_code ec;
        if (!std::filesystem::exists(filename, ec)) return false;

        const bool readOnly = (mode == O_RDONLY);
        _fd = ::open(filename, readOnly ? O_RDONLY : O_RDWR);
        if (_fd < 0) return false;

        struct stat st {};
        if (::fstat(_fd, &st) != 0 || st.st_size <= 0) {
            close();
            return false;
        }

        const int prot = readOnly ? PROT_READ : (mapmode ? mapmode : (PROT_READ | PROT_WRITE));
        void* ptr = ::mmap(nullptr, static_cast<size_t>(st.st_size), prot, MAP_SHARED, _fd, 0);
        if (ptr == MAP_FAILED) {
            close();
            return false;
        }

        _file_name = filename;
        _addr = ptr;
        _size = static_cast<size_t>(st.st_size);
        return true;
    }

    const char* filename() const { return _file_name.c_str(); }

    bool valid() const { return _addr != nullptr; }

   private:
    std::string _file_name;
    int _fd;
    void* _addr;
    size_t _size;
};
