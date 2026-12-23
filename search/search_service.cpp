#include "search/search_service.h"

#include <cwctype>
#include <utility>

namespace core {

namespace {

std::wstring lowerCopy(const std::wstring& text)
{
    std::wstring result;
    result.reserve(text.size());
    for (wchar_t ch : text) {
        result.push_back(static_cast<wchar_t>(std::towlower(ch)));
    }
    return result;
}

std::vector<std::wstring> splitTerms(const std::wstring& query)
{
    std::vector<std::wstring> terms;
    std::wstring current;
    for (wchar_t ch : query) {
        if (std::iswspace(ch) != 0) {
            if (!current.empty()) {
                terms.push_back(std::move(current));
                current.clear();
            }
        } else {
            current.push_back(static_cast<wchar_t>(std::towlower(ch)));
        }
    }
    if (!current.empty()) {
        terms.push_back(std::move(current));
    }
    return terms;
}

} // namespace

void SearchService::setEntries(std::vector<FileEntry> entries)
{
    entries_ = std::move(entries);
    haystacks_.clear();
    haystacks_.reserve(entries_.size());
    for (const FileEntry& entry : entries_) {
        std::wstring haystack = lowerCopy(entry.name);
        haystack.push_back(L' ');
        haystack += lowerCopy(entry.path);
        haystacks_.push_back(std::move(haystack));
    }
}

std::vector<FileEntry> SearchService::search(const std::wstring& query) const
{
    const std::vector<std::wstring> terms = splitTerms(query);
    std::vector<FileEntry> results;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        const std::wstring& haystack = haystacks_[i];
        bool matched = true;
        for (const std::wstring& term : terms) {
            if (haystack.find(term) == std::wstring::npos) {
                matched = false;
                break;
            }
        }
        if (matched) {
            results.push_back(entries_[i]);
        }
    }
    return results;
}

} // namespace core