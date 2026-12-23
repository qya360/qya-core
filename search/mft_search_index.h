#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "search/file_search_index.h"
#include "search/index_filter.h"
#include "search/search_query.h"

namespace core {

// One NTFS MFT/USN record in compact form. Full paths are never stored: every
// entry points at a shared lower-cased parent-directory path id, and the visible
// path is reconstructed from parent links only for the rows actually returned.
struct MftEntry {
    std::uint32_t recordNumber = 0;
    std::uint32_t parentRecord = 0;
    std::uint32_t nameOffset = 0; // same offset in names_ and lowerNames_
    std::uint32_t dirId = 0;      // parent directory path id
    std::int64_t modifiedEpoch = 0;
    std::uint16_t nameLength = 0;
    std::uint8_t isDirectory = 0;
    std::uint8_t kind = 0;
    std::uint8_t hiddenSystem = 0; // FILE_ATTRIBUTE_HIDDEN or FILE_ATTRIBUTE_SYSTEM
    std::uint8_t excluded = 0;     // omitted from search/count by the active filter
};

// Read-only view used by the persistence layer to stream entries to disk.
struct MftEntryView {
    std::uint32_t recordNumber = 0;
    std::uint32_t parentRecord = 0;
    const wchar_t* name = nullptr;
    std::uint32_t nameLength = 0;
    std::int64_t modifiedEpoch = 0;
    bool isDirectory = false;
    bool hiddenSystem = false;
};

// One USN journal change applied on top of a loaded snapshot. Events for the
// same record number are collapsed by the caller (last reason wins).
struct MftUsnChange {
    std::uint32_t recordNumber = 0;
    std::uint32_t parentRecord = 0;
    std::wstring name;
    std::int64_t modifiedEpoch = 0;
    bool isDirectory = false;
    bool deleted = false;
    bool hiddenSystem = false;
};

class MftVolume {
public:
    std::wstring root; // e.g. L"C:\\"

    void addEntry(std::uint32_t recordNumber, std::uint32_t parentRecord, std::wstring_view name,
                  bool isDirectory, std::int64_t modifiedEpoch, bool hiddenSystem = false);
    // Builds record lookup tables, deduplicated lower-cased directory paths and
    // the per-entry omitted flag for `filter`.
    void finalize(const SearchIndexFilterOptions& filter = {});

    std::size_t entryCount() const { return entries_.size(); }
    std::size_t visibleEntryCount() const;
    // Reserves storage before bulk loading a persisted snapshot.
    void reserveEntries(std::size_t entryCount);
    // Copies the entry at `index` into a caller-provided name view and flags.
    bool entryAt(std::size_t index, MftEntryView& out) const;
    // Applies incremental USN changes to a not-yet-finalized snapshot and
    // rebuilds all derived lookup tables. Returns false when the record space is
    // too sparse for direct addressing (caller must rebuild from scratch).
    bool applyUsnChanges(const std::vector<MftUsnChange>& changes, const SearchIndexFilterOptions& filter = {});
    // Diagnostic timings filled by the volume enumerator (milliseconds).
    std::uint32_t ioMs = 0;
    std::uint32_t parseMs = 0;
    std::uint32_t finalizeMs = 0;
    void search(const SearchQuery& query, std::uint32_t category, std::size_t& skipRemaining,
                std::size_t maxResults, SearchQueryResult& result,
                const FileSizeResolver* sizeResolver = nullptr) const;

private:
    struct DirPath {
        std::uint32_t offset = 0;
        std::uint32_t length = 0;
        std::uint8_t excluded = 0;
    };

    std::uint32_t buildDirectoryPath(std::uint32_t recordNumber, int depth, const SearchIndexFilterOptions& filter);
    std::wstring buildFullPath(const MftEntry& entry) const;

    std::vector<wchar_t> names_;
    std::vector<wchar_t> lowerNames_;
    std::vector<MftEntry> entries_;
    std::vector<DirPath> dirPaths_;
    std::vector<wchar_t> dirPathChars_;
    std::vector<std::int32_t> recordToEntry_;
    std::vector<std::int32_t> recordToDirId_;
    std::uint32_t maxRecord_ = 0;
    bool mapsBuilt_ = false;
};

// Read-only MFT-based full-disk index. Built from FSCTL_ENUM_USN_DATA (requires
// an elevated helper) so a 2-3 million entry index builds in seconds without
// touching the directory tree one folder at a time.
class MftSearchIndex {
public:
    void build(std::vector<MftVolume>&& volumes);
    std::size_t entryCount() const { return entryCount_; }

    SearchQueryResult search(const SearchQuery& query, std::uint32_t category, std::size_t offset,
                             std::size_t maxResults, const FileSizeResolver* sizeResolver = nullptr) const;
    SearchQueryResult search(const std::wstring& query, std::uint32_t category, std::size_t offset,
                             std::size_t maxResults) const;
    SearchQueryResult search(const std::wstring& query, std::uint32_t category, std::size_t maxResults) const
    {
        return search(query, category, 0, maxResults);
    }

private:
    std::vector<MftVolume> volumes_;
    std::size_t entryCount_ = 0;
};

std::vector<std::wstring> splitSearchTerms(const std::wstring& query);

} // namespace core