#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "desktop/desktop_rules.h"

namespace core {

struct Category {
    std::wstring name;
    std::uint32_t typeMask = 0;
    bool locked = false;
    bool folded = false;
};

// Collection of user categories. Categories are independent from desktop sort rules and
// never move files; they only describe which file kinds a card contains.
class CategoryBook {
public:
    CategoryBook();

    void setDefaults();
    const std::vector<Category>& categories() const { return categories_; }
    std::vector<Category>& mutableCategories() { return categories_; }

    bool renameCategory(int index, const std::wstring& name);
    bool addCategory(const std::wstring& name, std::uint32_t typeMask);
    bool removeCategory(int index);
    bool toggleLocked(int index);
    bool toggleFolded(int index);

    std::vector<int> fileIndices(int index, const std::vector<DesktopItem>& files) const;
    // Non-system desktop items whose file kind is not covered by any category.
    std::vector<int> unclassifiedFileIndices(const std::vector<DesktopItem>& files) const;

    std::wstring serialize() const;
    void parse(const std::wstring& text);

private:
    std::vector<Category> categories_;
};

std::uint32_t kindBit(FileKind kind);
std::wstring categoryTypeSummary(std::uint32_t mask);

} // namespace core