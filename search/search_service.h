#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "search/file_entry.h"

namespace core {

// In-memory file search over a list of entries. Matching rules:
// case-insensitive substring match; multiple whitespace-separated terms must all match
// the full path. This is the seam where a real index backend plugs in later.
class SearchService {
public:
    void setEntries(std::vector<FileEntry> entries);
    const std::vector<FileEntry>& entries() const { return entries_; }
    std::size_t entryCount() const { return entries_.size(); }

    // Returns matching entries in index order. An empty query returns all entries.
    std::vector<FileEntry> search(const std::wstring& query) const;

private:
    std::vector<FileEntry> entries_;
    std::vector<std::wstring> haystacks_; // lower-cased "name path" per entry
};

} // namespace core