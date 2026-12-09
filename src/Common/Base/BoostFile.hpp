#pragma once

#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

/*
 * Linux POSIX + C++17 std::filesystem 文件操作封装（零 Boost 依赖，保持原 BoostFile 接口兼容）
 */
class BoostFile {
   public:
    static constexpr int kModeReadOnly = O_RDONLY;
    static constexpr int kModeReadWrite = O_RDWR;

    BoostFile() : _fd(-1) {}

    ~BoostFile() { close_file(); }

    bool create_new_file(const char* name, int mode = kModeReadWrite, bool temporary = false) {
        (void)temporary;
        close_file();
        const int flags = (mode == kModeReadOnly ? O_RDONLY : O_RDWR) | O_CREAT | O_TRUNC;
        _fd = ::open(name, flags, 0644);
        return valid();
    }

    bool create_or_open_file(const char* name, int mode = kModeReadWrite, bool temporary = false) {
        (void)temporary;
        close_file();
        const int flags = (mode == kModeReadOnly ? O_RDONLY : O_RDWR) | O_CREAT;
        _fd = ::open(name, flags, 0644);
        return valid();
    }

    bool open_existing_file(const char* name, int mode = kModeReadWrite, bool temporary = false) {
        (void)temporary;
        close_file();
        const int flags = (mode == kModeReadOnly ? O_RDONLY : O_RDWR);
        _fd = ::open(name, flags);
        return valid();
    }

    bool is_invalid_file() const { return _fd < 0; }

    bool valid() const { return _fd >= 0; }

    void close_file() {
        if (_fd >= 0) {
            ::close(_fd);
            _fd = -1;
        }
    }

    bool truncate_file(std::size_t size) {
        if (!valid()) return false;
        return ::ftruncate(_fd, static_cast<off_t>(size)) == 0;
    }

    bool get_file_size(int64_t& size) const {
        if (!valid()) return false;
        struct stat st {};
        if (::fstat(_fd, &st) != 0) return false;
        size = static_cast<int64_t>(st.st_size);
        return true;
    }

    unsigned long long get_file_size() const {
        int64_t sz = 0;
        if (!get_file_size(sz) || sz < 0) return 0ULL;
        return static_cast<unsigned long long>(sz);
    }

    static unsigned long long get_file_size(const char* name) {
        std::error_code ec;
        auto sz = std::filesystem::file_size(name, ec);
        return ec ? 0ULL : static_cast<unsigned long long>(sz);
    }

    bool set_file_pointer(int64_t off, int whence) {
        if (!valid()) return false;
        return ::lseek(_fd, static_cast<off_t>(off), whence) != static_cast<off_t>(-1);
    }

    bool seek_to_begin(int offsize = 0) { return set_file_pointer(offsize, SEEK_SET); }

    bool seek_current(int offsize = 0) { return set_file_pointer(offsize, SEEK_CUR); }

    bool seek_to_end(int offsize = 0) { return set_file_pointer(offsize, SEEK_END); }

    bool get_file_pointer(int64_t& off) const {
        if (!valid()) return false;
        const off_t cur = ::lseek(_fd, 0, SEEK_CUR);
        if (cur == static_cast<off_t>(-1)) return false;
        off = static_cast<int64_t>(cur);
        return true;
    }

    unsigned long long get_file_pointer() const {
        int64_t off = 0;
        if (!get_file_pointer(off) || off < 0) return 0ULL;
        return static_cast<unsigned long long>(off);
    }

    bool write_file(const void* data, std::size_t numdata) {
        if (!valid()) return false;
        const char* ptr = static_cast<const char*>(data);
        std::size_t remain = numdata;
        while (remain > 0) {
            const ssize_t n = ::write(_fd, ptr, remain);
            if (n <= 0) return false;
            ptr += n;
            remain -= static_cast<std::size_t>(n);
        }
        return true;
    }

    bool write_file(const std::string& data) { return write_file(data.data(), data.size()); }

    bool read_file(void* data, std::size_t numdata) {
        if (!valid()) return false;
        const ssize_t n = ::read(_fd, data, numdata);
        return n >= 0 && static_cast<std::size_t>(n) == numdata;
    }

    int read_file_length(void* data, std::size_t numdata) {
        if (!valid()) return -1;
        return static_cast<int>(::read(_fd, data, numdata));
    }

   private:
    int _fd;

   public:
    static bool delete_file(const char* name) {
        std::error_code ec;
        return std::filesystem::remove(name, ec);
    }

    static bool read_file_contents(const char* filename, std::string& buffer) {
        BoostFile bf;
        if (!bf.open_existing_file(filename, kModeReadOnly)) return false;
        const unsigned long long filesize = bf.get_file_size();
        if (filesize == 0) return false;
        buffer.resize(static_cast<std::size_t>(filesize));
        return bf.read_file(&buffer[0], static_cast<std::size_t>(filesize));
    }

    static bool write_file_contents(const char* filename, const void* pdata, uint32_t datalen) {
        BoostFile bf;
        if (!bf.create_new_file(filename)) return false;
        return bf.write_file(pdata, datalen);
    }

    static bool create_directory(const char* name) {
        if (exists(name)) return true;
        std::error_code ec;
        return std::filesystem::create_directory(std::filesystem::path(name), ec);
    }

    static bool create_directories(const char* name) {
        if (exists(name)) return true;
        std::error_code ec;
        return std::filesystem::create_directories(std::filesystem::path(name), ec);
    }

    static bool exists(const char* name) {
        std::error_code ec;
        return std::filesystem::exists(std::filesystem::path(name), ec);
    }
};

typedef std::shared_ptr<BoostFile> BoostFilePtr;