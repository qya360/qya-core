#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "settings/app_settings.h"

namespace core {

enum class FileKind : int {
    Directory = 0,
    Document = 1,
    Archive = 2,
    Image = 3,
    Shortcut = 4,
    Url = 5,
    Video = 6,
    Audio = 7,
    Other = 8,
};

// One desktop item as needed by the sorting rules. Pure data so the core stays testable
// without touching the shell.
struct DesktopItem {
    std::wstring name;
    std::wstring path;
    std::wstring extension; // lower-case, without dot
    bool isDirectory = false;
    bool isSystem = false;
    std::int64_t createdTime = 0;
    int originalIndex = 0;
};

FileKind classifyDesktopItem(const DesktopItem& item);
FileKind classifyFileName(std::wstring_view fileName, bool isDirectory);
// Search-page category index: 0 all, 1 document, 2 image, 3 archive, 4 video,
// 5 audio, 6 directory, 7 other (shortcut/url/unclassified).
bool kindMatchesSearchCategory(FileKind kind, std::uint32_t category);
const wchar_t* fileKindLabel(FileKind kind);

// Computes the destination order of desktop icons (indices into `items`). System icons
// stay pinned first; the remaining items are ordered by the selected rule set.
std::vector<int> computeDesktopOrder(const std::vector<DesktopItem>& items, int organizeMode,
                                     const std::array<bool, kFileKindCount>& typeRules);

} // namespace core