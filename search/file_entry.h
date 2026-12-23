#pragma once

#include <string>

namespace core {

// Size sentinel used by the NTFS USN index: the journal carries names, parents
// and timestamps but no data size, so the UI resolves visible rows on demand.
constexpr unsigned long long kUnknownFileSize = 0xFFFFFFFFFFFFFFFFULL;

// One indexed file record. Plain data: no UI, no platform handles, no formatting.
struct FileEntry {
    std::wstring name;
    std::wstring path;
    unsigned long long sizeBytes = 0; // 0 for folders or unknown
    long long modifiedSinceEpoch = 0; // seconds since Unix epoch, 0 = unknown
    bool isDirectory = false;
};

} // namespace core