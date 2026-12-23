#include "category/category_book.h"

#include <sstream>

namespace core {

namespace {

std::wstring encodeField(const std::wstring& value)
{
    std::wstring out;
    for (wchar_t ch : value) {
        if (ch == L'%') {
            out += L"%25";
        } else if (ch == L'|') {
            out += L"%7C";
        } else if (ch == L';') {
            out += L"%3B";
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

std::wstring decodeField(const std::wstring& value)
{
    std::wstring out;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == L'%' && i + 2 < value.size()) {
            const std::wstring hex = value.substr(i + 1, 2);
            if (hex == L"25") {
                out.push_back(L'%');
                i += 2;
                continue;
            }
            if (hex == L"7C") {
                out.push_back(L'|');
                i += 2;
                continue;
            }
            if (hex == L"3B") {
                out.push_back(L';');
                i += 2;
                continue;
            }
        }
        out.push_back(value[i]);
    }
    return out;
}

std::vector<std::wstring> split(const std::wstring& text, wchar_t delimiter)
{
    std::vector<std::wstring> parts;
    std::wstring current;
    for (wchar_t ch : text) {
        if (ch == delimiter) {
            parts.push_back(current);
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    parts.push_back(current);
    return parts;
}

} // namespace

std::uint32_t kindBit(FileKind kind)
{
    return 1U << static_cast<unsigned>(kind);
}

std::wstring categoryTypeSummary(std::uint32_t mask)
{
    std::wstring result;
    for (int i = 0; i < kFileKindCount; ++i) {
        if ((mask & (1U << static_cast<unsigned>(i))) == 0) {
            continue;
        }
        if (!result.empty()) {
            result += L"、";
        }
        result += fileKindLabel(static_cast<FileKind>(i));
    }
    return result.empty() ? L"未选择类型" : result;
}

CategoryBook::CategoryBook()
{
    setDefaults();
}

void CategoryBook::setDefaults()
{
    categories_.clear();
    categories_.push_back(Category{ L"文档", kindBit(FileKind::Document), false, false });
    categories_.push_back(Category{ L"设计素材", kindBit(FileKind::Image), false, false });
    categories_.push_back(Category{ L"压缩包", kindBit(FileKind::Archive), false, true });
}

bool CategoryBook::renameCategory(int index, const std::wstring& name)
{
    if (index < 0 || index >= static_cast<int>(categories_.size()) || name.empty()) {
        return false;
    }
    Category& category = categories_[static_cast<std::size_t>(index)];
    if (category.locked) {
        return false;
    }
    category.name = name;
    return true;
}

bool CategoryBook::addCategory(const std::wstring& name, std::uint32_t typeMask)
{
    if (name.empty() || typeMask == 0) {
        return false;
    }
    categories_.push_back(Category{ name, typeMask, false, false });
    return true;
}

bool CategoryBook::removeCategory(int index)
{
    if (index < 0 || index >= static_cast<int>(categories_.size())) {
        return false;
    }
    const Category& category = categories_[static_cast<std::size_t>(index)];
    if (category.locked || categories_.size() <= 1) {
        return false;
    }
    categories_.erase(categories_.begin() + index);
    return true;
}

bool CategoryBook::toggleLocked(int index)
{
    if (index < 0 || index >= static_cast<int>(categories_.size())) {
        return false;
    }
    categories_[static_cast<std::size_t>(index)].locked = !categories_[static_cast<std::size_t>(index)].locked;
    return true;
}

bool CategoryBook::toggleFolded(int index)
{
    if (index < 0 || index >= static_cast<int>(categories_.size())) {
        return false;
    }
    categories_[static_cast<std::size_t>(index)].folded = !categories_[static_cast<std::size_t>(index)].folded;
    return true;
}

std::vector<int> CategoryBook::fileIndices(int index, const std::vector<DesktopItem>& files) const
{
    std::vector<int> result;
    if (index < 0 || index >= static_cast<int>(categories_.size())) {
        return result;
    }
    const std::uint32_t mask = categories_[static_cast<std::size_t>(index)].typeMask;
    for (int i = 0; i < static_cast<int>(files.size()); ++i) {
        const DesktopItem& item = files[static_cast<std::size_t>(i)];
        if (item.isSystem) {
            continue;
        }
        const FileKind kind = classifyDesktopItem(item);
        if ((mask & kindBit(kind)) != 0) {
            result.push_back(i);
        }
    }
    return result;
}

std::vector<int> CategoryBook::unclassifiedFileIndices(const std::vector<DesktopItem>& files) const
{
    std::uint32_t covered = 0;
    for (const Category& category : categories_) {
        covered |= category.typeMask;
    }
    std::vector<int> result;
    for (int i = 0; i < static_cast<int>(files.size()); ++i) {
        const DesktopItem& item = files[static_cast<std::size_t>(i)];
        if (item.isSystem) {
            continue;
        }
        const FileKind kind = classifyDesktopItem(item);
        if ((covered & kindBit(kind)) == 0) {
            result.push_back(i);
        }
    }
    return result;
}

std::wstring CategoryBook::serialize() const
{
    std::wstring out;
    for (std::size_t i = 0; i < categories_.size(); ++i) {
        const Category& c = categories_[i];
        if (i > 0) {
            out.push_back(L';');
        }
        out += encodeField(c.name);
        out.push_back(L'|');
        out += std::to_wstring(c.typeMask);
        out.push_back(L'|');
        out.push_back(c.locked ? L'1' : L'0');
        out.push_back(L'|');
        out.push_back(c.folded ? L'1' : L'0');
    }
    return out;
}

void CategoryBook::parse(const std::wstring& text)
{
    std::vector<Category> parsed;
    const std::vector<std::wstring> rows = split(text, L';');
    for (const std::wstring& row : rows) {
        if (row.empty()) {
            continue;
        }
        const std::vector<std::wstring> fields = split(row, L'|');
        if (fields.size() != 4) {
            continue;
        }
        Category c;
        c.name = decodeField(fields[0]);
        try {
            c.typeMask = static_cast<std::uint32_t>(std::stoul(fields[1]));
        } catch (...) {
            c.typeMask = 0;
        }
        c.locked = fields[2] == L"1";
        c.folded = fields[3] == L"1";
        if (!c.name.empty() && c.typeMask != 0) {
            parsed.push_back(std::move(c));
        }
    }
    if (!parsed.empty()) {
        categories_ = std::move(parsed);
    } else {
        setDefaults();
    }
}

} // namespace core