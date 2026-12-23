#pragma once

#include <cstddef>

namespace core {

// Index-time filter policy shared by the NTFS MFT index and the directory-walk
// fallback. Kept in core so both paths classify paths identically.
struct SearchIndexFilterOptions {
    // Skip recycle-bin, system metadata, Windows component/temporary stores and
    // per-user temp/crash-dump directories. These dominate raw entry counts while
    // being meaningless for a user-facing file search.
    bool excludeJunkPaths = true;
    // Optional: skip files/folders carrying FILE_ATTRIBUTE_HIDDEN or FILE_ATTRIBUTE_SYSTEM.
    bool excludeHiddenSystem = false;
};

// `lowerPath` is a lower-cased full path such as L"c:\\windows\\winsxs\\x".
bool isExcludedJunkDirectoryPath(const wchar_t* lowerPath, std::size_t length);
// `lowerName` is a lower-cased file name without any directory component.
bool isExcludedJunkFileName(const wchar_t* lowerName, std::size_t length);

} // namespace core