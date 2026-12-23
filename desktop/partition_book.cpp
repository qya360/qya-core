#include "desktop/partition_book.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <sstream>

#include "desktop/desktop_rules.h"

namespace core {

namespace {

constexpr float kLogicalWidth = 252.0f;
constexpr float kLogicalHeight = 252.0f;
constexpr float kLogicalGap = 14.0f;
constexpr float kLogicalMargin = 24.0f;

std::wstring escapeField(const std::wstring& value)
{
    std::wstring out;
    for (wchar_t ch : value) {
        if (ch == L'\\') {
            out += L"\\\\";
        } else if (ch == L'\t' || ch == L'\n' || ch == L'\r') {
            out += L' ';
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

std::wstring unescapeField(const std::wstring& value)
{
    std::wstring out;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == L'\\' && i + 1 < value.size()) {
            out.push_back(value[++i]);
        } else {
            out.push_back(value[i]);
        }
    }
    return out;
}

int parseInt(const std::wstring& text, int fallback)
{
    try {
        return std::stoi(text);
    } catch (...) {
        return fallback;
    }
}

std::uint32_t kindMask(std::initializer_list<FileKind> kinds)
{
    std::uint32_t mask = 0;
    for (FileKind kind : kinds) {
        mask |= (1u << static_cast<int>(kind));
    }
    return mask;
}

} // namespace

DesktopPartition defaultPartitionAt(int slot, int workLeft, int workTop, int workWidth, int workHeight, float scale)
{
    if (scale <= 0.0f) {
        scale = 1.0f;
    }
    const int boxW = static_cast<int>(std::lround(kLogicalWidth * scale));
    const int boxH = static_cast<int>(std::lround(kLogicalHeight * scale));
    const int gap = static_cast<int>(std::lround(kLogicalGap * scale));
    const int margin = static_cast<int>(std::lround(kLogicalMargin * scale));
    const int count = 3;
    const int totalW = count * boxW + (count - 1) * gap;
    const int startX = workLeft + std::max(margin, workWidth - margin - totalW);
    const int y = workTop + std::max(margin, workHeight - margin - boxH);

    DesktopPartition box;
    box.x = startX + slot * (boxW + gap);
    box.y = y;
    box.width = boxW;
    box.height = boxH;
    switch (slot) {
    case 0:
        box.name = L"文档";
        box.typeMask = kindMask({ FileKind::Document });
        break;
    case 1:
        box.name = L"图片";
        box.typeMask = kindMask({ FileKind::Image });
        break;
    default:
        box.name = L"压缩";
        box.typeMask = kindMask({ FileKind::Archive });
        break;
    }
    return box;
}

void PartitionBook::ensureDefaults(int workLeft, int workTop, int workWidth, int workHeight, float scale)
{
    if (!boxes.empty()) {
        return;
    }
    resetGeometry(workLeft, workTop, workWidth, workHeight, scale);
}

void PartitionBook::resetGeometry(int workLeft, int workTop, int workWidth, int workHeight, float scale)
{
    const std::vector<DesktopPartition> defaults = {
        defaultPartitionAt(0, workLeft, workTop, workWidth, workHeight, scale),
        defaultPartitionAt(1, workLeft, workTop, workWidth, workHeight, scale),
        defaultPartitionAt(2, workLeft, workTop, workWidth, workHeight, scale),
    };
    if (boxes.empty()) {
        boxes = defaults;
        return;
    }
    for (std::size_t i = 0; i < boxes.size() && i < defaults.size(); ++i) {
        boxes[i].x = defaults[i].x;
        boxes[i].y = defaults[i].y;
        boxes[i].width = defaults[i].width;
        boxes[i].height = defaults[i].height;
        boxes[i].collapsed = false;
        boxes[i].viewMode = 0;
    }
    for (std::size_t i = boxes.size(); i < defaults.size(); ++i) {
        boxes.push_back(defaults[i]);
    }
}

bool PartitionBook::addBox(const std::wstring& name, std::uint32_t typeMask, int workLeft, int workTop, int workWidth,
                           int workHeight, float scale)
{
    if (name.empty() || boxes.size() >= 12) {
        return false;
    }
    if (scale <= 0.0f) {
        scale = 1.0f;
    }
    DesktopPartition box;
    box.name = name;
    box.typeMask = typeMask != 0 ? typeMask : kindMask({ FileKind::Other });
    box.width = static_cast<int>(std::lround(kLogicalWidth * scale));
    box.height = static_cast<int>(std::lround(kLogicalHeight * scale));
    const int margin = static_cast<int>(std::lround(kLogicalMargin * scale));
    const int offset = static_cast<int>(boxes.size()) * static_cast<int>(std::lround(28.0f * scale));
    box.x = workLeft + margin + offset;
    box.y = workTop + margin + offset;
    if (box.x + box.width > workLeft + workWidth) {
        box.x = workLeft + std::max(margin, workWidth - box.width - margin);
    }
    if (box.y + box.height > workTop + workHeight) {
        box.y = workTop + std::max(margin, workHeight - box.height - margin);
    }
    boxes.push_back(std::move(box));
    return true;
}

bool PartitionBook::removeBox(int index)
{
    if (index < 0 || index >= static_cast<int>(boxes.size())) {
        return false;
    }
    if (boxes[static_cast<std::size_t>(index)].locked) {
        return false;
    }
    boxes.erase(boxes.begin() + index);
    return true;
}

bool PartitionBook::renameBox(int index, const std::wstring& name)
{
    if (name.empty() || index < 0 || index >= static_cast<int>(boxes.size())) {
        return false;
    }
    if (boxes[static_cast<std::size_t>(index)].locked) {
        return false;
    }
    boxes[static_cast<std::size_t>(index)].name = name;
    return true;
}

std::wstring PartitionBook::serialize() const
{
    std::wstring out;
    for (const DesktopPartition& box : boxes) {
        out += escapeField(box.name);
        out.push_back(L'\t');
        out += std::to_wstring(box.typeMask);
        out.push_back(L'\t');
        out += std::to_wstring(box.x);
        out.push_back(L'\t');
        out += std::to_wstring(box.y);
        out.push_back(L'\t');
        out += std::to_wstring(box.width);
        out.push_back(L'\t');
        out += std::to_wstring(box.height);
        out.push_back(L'\t');
        out += box.collapsed ? L"1" : L"0";
        out.push_back(L'\t');
        out += box.locked ? L"1" : L"0";
        out.push_back(L'\t');
        out += std::to_wstring(box.viewMode);
        out.push_back(L'\n');
    }
    return out;
}

bool PartitionBook::parse(const std::wstring& text)
{
    std::vector<DesktopPartition> parsed;
    std::wistringstream stream(text);
    std::wstring row;
    while (std::getline(stream, row)) {
        if (!row.empty() && row.back() == L'\r') {
            row.pop_back();
        }
        if (row.empty()) {
            continue;
        }
        std::vector<std::wstring> fields;
        std::size_t start = 0;
        while (true) {
            const std::size_t tab = row.find(L'\t', start);
            if (tab == std::wstring::npos) {
                fields.push_back(row.substr(start));
                break;
            }
            fields.push_back(row.substr(start, tab - start));
            start = tab + 1;
        }
        if (fields.size() < 9) {
            continue;
        }
        DesktopPartition box;
        box.name = unescapeField(fields[0]);
        box.typeMask = static_cast<std::uint32_t>(std::max(0, parseInt(fields[1], 0)));
        box.x = parseInt(fields[2], 0);
        box.y = parseInt(fields[3], 0);
        box.width = std::max(60, parseInt(fields[4], 200));
        box.height = std::max(36, parseInt(fields[5], 200));
        box.collapsed = fields[6] == L"1";
        box.locked = fields[7] == L"1";
        box.viewMode = parseInt(fields[8], 0) == 1 ? 1 : 0;
        if (!box.name.empty()) {
            parsed.push_back(std::move(box));
        }
    }
    if (parsed.empty()) {
        return false;
    }
    boxes = std::move(parsed);
    return true;
}

} // namespace core