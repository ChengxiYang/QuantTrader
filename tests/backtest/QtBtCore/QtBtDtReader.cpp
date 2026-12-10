#include "QtBtDtReader.h"

#include "Common/Base/StrUtil.hpp"
#include "Includes/QtConfig.hpp"

#include "Common/SysUtils/QtCmpHelper.hpp"

// By Wesley @ 2022.01.05
#include "Common/Base/fmtlib.h"
template <typename... Args>
inline void pipe_btreader_log(IBtDtReaderSink* sink, QTLogLevel ll, const char* format, const Args&... args) {
    if (sink == NULL) return;

    static thread_local char buffer[512] = {0};
    memset(buffer, 0, 512);
    fmt::format_to(buffer, format, args...);

    sink->reader_log(ll, buffer);
}

namespace {
/*
 *	处理块数据（仅支持V2格式，负责解压）
 */
bool proc_block_data(std::string& content, bool isBar, bool bKeepHead = true) {
    (void)isBar;
    BlockHeader* header = (BlockHeader*)content.data();

    if (header->is_old_version()) {
        return false;
    }

    // 如果没有压缩，直接返回
    if (!header->is_compressed()) {
        if (!bKeepHead) content.erase(0, BLOCK_HEADER_SIZE);
        return true;
    }

    BlockHeaderV2* blkV2 = (BlockHeaderV2*)content.c_str();
    if (content.size() != (sizeof(BlockHeaderV2) + blkV2->_size)) {
        return false;
    }

    // 将文件头后面的数据进行解压
    std::string buffer = WTSCmpHelper::uncompress_data(content.data() + BLOCK_HEADERV2_SIZE, (std::size_t)blkV2->_size);

    if (bKeepHead) {
        content.resize(BLOCK_HEADER_SIZE);
        content.append(buffer);
        header = (BlockHeader*)content.data();
        header->_version = BLOCK_VERSION_RAW_V2;
    } else {
        content.swap(buffer);
    }

    return true;
}
}  // namespace

WtBtDtReader::WtBtDtReader() {}

WtBtDtReader::~WtBtDtReader() {}

void WtBtDtReader::init(const DataStoreConfig& cfg, IBtDtReaderSink* sink) {
    _sink = sink;

    _base_dir = cfg.path;
    _base_dir = StrUtil::standardisePath(_base_dir);

    pipe_btreader_log(_sink, LL_INFO, "WtBtDtReader initialized, root data dir is {}", _base_dir);
}

bool WtBtDtReader::read_raw_bars(const char* exchg, const char* code, QTKlinePeriod period, std::string& buffer) {
    std::stringstream ss;
    ss << _base_dir << "his/" << PERIOD_NAME[period] << "/" << exchg << "/" << code << ".dsb";
    std::string filename = ss.str();
    if (!StdFile::exists(filename.c_str())) {
        pipe_btreader_log(_sink, LL_WARN, "Back {} data file {} not exists", PERIOD_NAME[period], filename);
        return false;
    }

    pipe_btreader_log(_sink, LL_DEBUG, "Reading back {} bars from file {}...", PERIOD_NAME[period], filename);
    StdFile::read_file_content(filename.c_str(), buffer);
    bool bSucc = proc_block_data(buffer, true, false);
    if (!bSucc)
        pipe_btreader_log(_sink, LL_ERROR, "Processing back {} data from file {} failed", PERIOD_NAME[period],
                          filename);

    return bSucc;
}

bool WtBtDtReader::read_raw_ticks(const char* exchg, const char* code, uint32_t uDate, std::string& buffer) {
    std::stringstream ss;
    ss << _base_dir << "his/ticks/" << exchg << "/" << uDate << "/" << code << ".dsb";
    std::string filename = ss.str();
    if (!StdFile::exists(filename.c_str())) {
        pipe_btreader_log(_sink, LL_WARN, "Back tick data file {} not exists", filename);
        return false;
    }

    StdFile::read_file_content(filename.c_str(), buffer);
    bool bSucc = proc_block_data(buffer, false, false);
    if (!bSucc) pipe_btreader_log(_sink, LL_ERROR, "Processing back tick data from file {} failed", filename);

    return bSucc;
}

bool WtBtDtReader::read_raw_order_details(const char* exchg, const char* code, uint32_t uDate, std::string& buffer) {
    std::stringstream ss;
    ss << _base_dir << "his/orders/" << exchg << "/" << uDate << "/" << code << ".dsb";
    std::string filename = ss.str();
    if (!StdFile::exists(filename.c_str())) {
        pipe_btreader_log(_sink, LL_WARN, "Back order detail data file {} not exists", filename);
        return false;
    }

    StdFile::read_file_content(filename.c_str(), buffer);
    bool bSucc = proc_block_data(buffer, false, false);
    if (!bSucc) pipe_btreader_log(_sink, LL_ERROR, "Processing back order detail data from file {} failed", filename);

    return bSucc;
}

bool WtBtDtReader::read_raw_order_queues(const char* exchg, const char* code, uint32_t uDate, std::string& buffer) {
    std::stringstream ss;
    ss << _base_dir << "his/queue/" << exchg << "/" << uDate << "/" << code << ".dsb";
    std::string filename = ss.str();
    if (!StdFile::exists(filename.c_str())) {
        pipe_btreader_log(_sink, LL_WARN, "Back order queue data file {} not exists", filename);
        return false;
    }

    StdFile::read_file_content(filename.c_str(), buffer);
    bool bSucc = proc_block_data(buffer, false, false);
    if (!bSucc) pipe_btreader_log(_sink, LL_ERROR, "Processing back order queue data from file {} failed", filename);

    return bSucc;
}

bool WtBtDtReader::read_raw_transactions(const char* exchg, const char* code, uint32_t uDate, std::string& buffer) {
    std::stringstream ss;
    ss << _base_dir << "his/trans/" << exchg << "/" << uDate << "/" << code << ".dsb";
    std::string filename = ss.str();
    if (!StdFile::exists(filename.c_str())) {
        pipe_btreader_log(_sink, LL_WARN, "Back transaction data file {} not exists", filename);
        return false;
    }

    StdFile::read_file_content(filename.c_str(), buffer);
    bool bSucc = proc_block_data(buffer, false, false);
    if (!bSucc) pipe_btreader_log(_sink, LL_ERROR, "Processing back transaction data from file {} failed", filename);

    return bSucc;
}