#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace core {

struct QueryTerm {
    std::wstring text; // lower-cased substring or wildcard pattern
    bool wildcard = false;
};

// Parsed file-search query. Plain terms are AND-ed; `ext:` filters extensions,
// `size:` filters byte size, `date:` filters modification time, and `path:`
// limits results to a folder subtree. `nowEpoch` is only used for relative date
// conditions such as `date:7d` / `date:today`.
struct SearchQuery {
    std::vector<QueryTerm> terms;
    std::vector<std::wstring> extensions; // lower-case extension patterns, no leading dot
    bool hasSizeFilter = false;
    unsigned long long sizeMin = 0;
    unsigned long long sizeMax = 0xFFFFFFFFFFFFFFFFULL;
    bool hasDateFilter = false;
    std::int64_t dateMin = INT64_MIN; // inclusive
    std::int64_t dateMax = INT64_MAX; // exclusive
    std::wstring pathPrefix;          // lower-case, normalized with trailing backslash

    bool hasTextTerms() const { return !terms.empty(); }
    bool hasAnyFilter() const
    {
        return hasSizeFilter || hasDateFilter || !extensions.empty() || !pathPrefix.empty();
    }
};

using FileSizeResolver = std::function<bool(const std::wstring& path, unsigned long long& size)>;

SearchQuery parseSearchQuery(const std::wstring& text, std::int64_t nowEpoch = 0);

// Literal runs worth highlighting in rendered names/paths (wildcards are split
// into their non-wildcard pieces; conditions are skipped).
std::vector<std::wstring> queryHighlightLiterals(const SearchQuery& query);

wchar_t foldSearchChar(wchar_t ch);
void appendLowerSearch(std::wstring& out, std::wstring_view text);
bool containsLower(std::wstring_view haystack, std::wstring_view needle);
bool wildcardMatch(const wchar_t* pattern, std::size_t patternLength, const wchar_t* text, std::size_t textLength);
bool lowerStartsWith(std::wstring_view text, std::wstring_view prefix);

// Shared metadata predicates used by both the MFT index and the directory walk index.
bool queryExtensionMatches(const SearchQuery& query, const wchar_t* lowerName, std::size_t nameLength,
                           bool isDirectory);
bool queryDateMatches(const SearchQuery& query, std::int64_t modifiedEpoch);

// Checks all parsed text terms. Ordinary terms match the file/folder name only;
// a term containing `\` or `/` matches the full lower-cased path.
bool queryTextMatches(const SearchQuery& query, std::wstring_view lowerName, std::wstring_view lowerFullPath);

} // namespace core