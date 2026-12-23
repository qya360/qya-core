#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "search/file_entry.h"
#include "search/search_query.h"

namespace core {

struct SearchQueryResult {
    std::uint64_t totalMatches = 0;
    std::vector<FileEntry> entries;
};

// Compact, immutable full-disk index owned by the search service process.
// Each worker fills its own Block without locking; after the scan finishes the
// blocks are handed over as-is (no giant copy). Paths are stored twice: the
// original text for display and a lower-cased copy so matching never allocates
// per entry and never re-folds case during a query.
class FileSearchIndex {
public:
    struct EntryRef {
        std::uint32_t pathOffset = 0;
        std::uint32_t pathLength = 0;
        std::uint64_t sizeBytes = 0;
        std::int64_t modifiedEpoch = 0;
        std::uint8_t kind = 0;
        std::uint8_t isDirectory = 0;
        std::uint16_t reserved = 0;
    };

    struct Block {
        std::vector<wchar_t> paths;
        std::vector<wchar_t> lowerPaths;
        std::vector<EntryRef> entries;

        void reserve(std::size_t entryCount, std::size_t charCount);
        void add(std::wstring_view path, bool isDirectory, std::uint64_t sizeBytes,
                 std::int64_t modifiedEpoch);
    };

    void build(std::vector<Block>&& blocks);
    std::size_t entryCount() const { return entryCount_; }
    std::size_t blockCount() const { return blocks_.size(); }

    // `category` follows the file-search page: 0 all, 1 document, 2 image,
    // 3 archive, 4 video, 5 audio, 6 directory, 7 other.
    SearchQueryResult search(const SearchQuery& query, std::uint32_t category, std::size_t offset,
                             std::size_t maxResults) const;
    SearchQueryResult search(const std::wstring& query, std::uint32_t category, std::size_t offset,
                             std::size_t maxResults) const;
    SearchQueryResult search(const std::wstring& query, std::uint32_t category, std::size_t maxResults) const
    {
        return search(query, category, 0, maxResults);
    }

private:
    std::vector<Block> blocks_;
    std::size_t entryCount_ = 0;
};

} // namespace core