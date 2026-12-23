#include "search/search_protocol.h"

#include <cstring>
#include <limits>
#include <utility>

namespace infra::ipc {

namespace {

class Writer {
public:
    void u8(std::uint8_t value) { bytes_.push_back(value); }

    void u32(std::uint32_t value)
    {
        bytes_.push_back(static_cast<std::uint8_t>(value & 0xFFu));
        bytes_.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
        bytes_.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
        bytes_.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
    }

    void u64(std::uint64_t value)
    {
        u32(static_cast<std::uint32_t>(value & 0xFFFFFFFFu));
        u32(static_cast<std::uint32_t>((value >> 32) & 0xFFFFFFFFu));
    }

    void i64(std::int64_t value) { u64(static_cast<std::uint64_t>(value)); }

    void boolean(bool value) { u8(value ? 1 : 0); }

    void string(const std::wstring& value)
    {
        const std::uint64_t byteCount = static_cast<std::uint64_t>(value.size()) * sizeof(wchar_t);
        if (value.size() > 0x7FFFFFFFu || byteCount > 0xFFFFFFFFull) {
            u32(0);
            return;
        }
        u32(static_cast<std::uint32_t>(byteCount));
        const auto* data = reinterpret_cast<const std::uint8_t*>(value.data());
        bytes_.insert(bytes_.end(), data, data + byteCount);
    }

    std::vector<std::uint8_t> take() { return std::move(bytes_); }

private:
    std::vector<std::uint8_t> bytes_;
};

class Reader {
public:
    explicit Reader(const std::vector<std::uint8_t>& bytes) : bytes_(bytes) {}

    bool u8(std::uint8_t& value)
    {
        if (remaining() < 1) {
            return false;
        }
        value = bytes_[pos_++];
        return true;
    }

    bool u32(std::uint32_t& value)
    {
        if (remaining() < 4) {
            return false;
        }
        value = static_cast<std::uint32_t>(bytes_[pos_]) | (static_cast<std::uint32_t>(bytes_[pos_ + 1]) << 8) |
                (static_cast<std::uint32_t>(bytes_[pos_ + 2]) << 16) |
                (static_cast<std::uint32_t>(bytes_[pos_ + 3]) << 24);
        pos_ += 4;
        return true;
    }

    bool u64(std::uint64_t& value)
    {
        std::uint32_t low = 0;
        std::uint32_t high = 0;
        if (!u32(low) || !u32(high)) {
            return false;
        }
        value = static_cast<std::uint64_t>(low) | (static_cast<std::uint64_t>(high) << 32);
        return true;
    }

    bool i64(std::int64_t& value)
    {
        std::uint64_t raw = 0;
        if (!u64(raw)) {
            return false;
        }
        value = static_cast<std::int64_t>(raw);
        return true;
    }

    bool boolean(bool& value)
    {
        std::uint8_t raw = 0;
        if (!u8(raw)) {
            return false;
        }
        value = raw != 0;
        return true;
    }

    bool string(std::wstring& value)
    {
        std::uint32_t byteCount = 0;
        if (!u32(byteCount)) {
            return false;
        }
        if ((byteCount % sizeof(wchar_t)) != 0 || remaining() < byteCount) {
            return false;
        }
        const std::size_t count = byteCount / sizeof(wchar_t);
        value.resize(count);
        if (byteCount > 0) {
            std::memcpy(value.data(), bytes_.data() + pos_, byteCount);
        }
        pos_ += byteCount;
        return true;
    }

    bool atEnd() const { return pos_ == bytes_.size(); }

private:
    std::size_t remaining() const { return bytes_.size() - pos_; }

    const std::vector<std::uint8_t>& bytes_;
    std::size_t pos_ = 0;
};

} // namespace

std::vector<std::uint8_t> encodeBuildIndex(const BuildIndexRequest& request)
{
    Writer writer;
    writer.u32(request.maxEntries);
    writer.u32(request.flags);
    writer.string(request.databasePath);
    return writer.take();
}

bool decodeBuildIndex(const std::vector<std::uint8_t>& payload, BuildIndexRequest& out)
{
    Reader reader(payload);
    return reader.u32(out.maxEntries) && reader.u32(out.flags) && reader.string(out.databasePath) &&
           reader.atEnd();
}

std::vector<std::uint8_t> encodeSearchRequest(std::uint32_t requestId, const std::wstring& query,
                                              std::uint32_t category, std::uint32_t maxResults,
                                              std::uint32_t offset)
{
    Writer writer;
    writer.u32(requestId);
    writer.string(query);
    writer.u32(category);
    writer.u32(maxResults);
    writer.u32(offset);
    return writer.take();
}

bool decodeSearchRequest(const std::vector<std::uint8_t>& payload, std::uint32_t& requestId, std::wstring& query,
                         std::uint32_t& category, std::uint32_t& maxResults, std::uint32_t& offset)
{
    Reader reader(payload);
    return reader.u32(requestId) && reader.string(query) && reader.u32(category) && reader.u32(maxResults) &&
           reader.u32(offset) && reader.atEnd();
}

std::vector<std::uint8_t> encodeIndexReady(const IndexReady& ready)
{
    Writer writer;
    writer.u32(ready.totalEntries);
    writer.u32(ready.buildMs);
    return writer.take();
}

bool decodeIndexReady(const std::vector<std::uint8_t>& payload, IndexReady& out)
{
    Reader reader(payload);
    return reader.u32(out.totalEntries) && reader.u32(out.buildMs) && reader.atEnd();
}

std::vector<std::uint8_t> encodeIndexProgress(const IndexProgress& progress)
{
    Writer writer;
    writer.u64(progress.scanned);
    return writer.take();
}

bool decodeIndexProgress(const std::vector<std::uint8_t>& payload, IndexProgress& out)
{
    Reader reader(payload);
    return reader.u64(out.scanned) && reader.atEnd();
}

std::vector<std::uint8_t> encodeSearchResult(const SearchResult& result)
{
    Writer writer;
    writer.u32(result.requestId);
    writer.u64(result.totalMatches);
    writer.u32(static_cast<std::uint32_t>(result.entries.size()));
    for (const core::FileEntry& entry : result.entries) {
        writer.string(entry.name);
        writer.string(entry.path);
        writer.u64(static_cast<std::uint64_t>(entry.sizeBytes));
        writer.i64(static_cast<std::int64_t>(entry.modifiedSinceEpoch));
        writer.boolean(entry.isDirectory);
    }
    return writer.take();
}

bool decodeSearchResult(const std::vector<std::uint8_t>& payload, SearchResult& out)
{
    Reader reader(payload);
    std::uint32_t count = 0;
    if (!reader.u32(out.requestId) || !reader.u64(out.totalMatches) || !reader.u32(count)) {
        return false;
    }
    if (count > kMaxEntriesPerFrame) {
        return false;
    }
    out.entries.clear();
    out.entries.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        core::FileEntry entry;
        std::uint64_t sizeBytes = 0;
        std::int64_t modified = 0;
        bool isDirectory = false;
        if (!reader.string(entry.name) || !reader.string(entry.path) || !reader.u64(sizeBytes) ||
            !reader.i64(modified) || !reader.boolean(isDirectory)) {
            return false;
        }
        entry.sizeBytes = static_cast<unsigned long long>(sizeBytes);
        entry.modifiedSinceEpoch = static_cast<long long>(modified);
        entry.isDirectory = isDirectory;
        out.entries.push_back(std::move(entry));
    }
    return reader.atEnd();
}

std::vector<std::uint8_t> encodeError(const std::wstring& message)
{
    Writer writer;
    writer.string(message);
    return writer.take();
}

bool decodeError(const std::vector<std::uint8_t>& payload, std::wstring& message)
{
    Reader reader(payload);
    return reader.string(message) && reader.atEnd();
}

} // namespace infra::ipc