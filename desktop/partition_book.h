#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace core {

struct DesktopPartition {
    std::wstring name;
    std::uint32_t typeMask = 0; // bit per core::FileKind
    int x = 0;                  // physical screen pixels (top-left of the box)
    int y = 0;
    int width = 0;              // physical pixels
    int height = 0;
    bool collapsed = false;
    bool locked = false;
    int viewMode = 0;           // 0 = icon mode, 1 = list mode
};

// Pure data model for desktop partitions ("fences"): defaults, serialization and
// geometry helpers shared by the shell integration and the overlay UI.
class PartitionBook {
public:
    std::vector<DesktopPartition> boxes;

    void ensureDefaults(int workLeft, int workTop, int workWidth, int workHeight, float scale);
    void resetGeometry(int workLeft, int workTop, int workWidth, int workHeight, float scale);
    bool addBox(const std::wstring& name, std::uint32_t typeMask, int workLeft, int workTop, int workWidth,
                int workHeight, float scale);
    bool removeBox(int index);
    bool renameBox(int index, const std::wstring& name);
    int count() const { return static_cast<int>(boxes.size()); }

    std::wstring serialize() const;
    bool parse(const std::wstring& text);
};

DesktopPartition defaultPartitionAt(int slot, int workLeft, int workTop, int workWidth, int workHeight, float scale);

} // namespace core