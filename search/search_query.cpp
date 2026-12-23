#include "search/search_query.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <cwctype>
#include <limits>
#include <string>
#include <utility>

namespace core {

namespace {

constexpr unsigned long long kMaxSize = 0xFFFFFFFFFFFFFFFFULL;

struct RawToken {
    std::wstring text;
    bool quoted = false;
};

bool isSpace(wchar_t ch)
{
    return std::iswspace(ch) != 0;
}

wchar_t lowerChar(wchar_t ch)
{
    if (ch >= L'A' && ch <= L'Z') {
        return static_cast<wchar_t>(ch - L'A' + L'a');
    }
    if (ch < 128) {
        return ch;
    }
    return static_cast<wchar_t>(std::towlower(ch));
}

std::vector<RawToken> tokenize(const std::wstring& text)
{
    std::vector<RawToken> tokens;
    RawToken current;
    bool inQuote = false;
    bool hasChar = false;
    for (wchar_t ch : text) {
        if (ch == L'"') {
            inQuote = !inQuote;
            current.quoted = true;
            hasChar = true;
            continue;
        }
        if (!inQuote && isSpace(ch)) {
            if (hasChar) {
                tokens.push_back(std::move(current));
                current = RawToken{};
                hasChar = false;
            }
            continue;
        }
        current.text.push_back(lowerChar(ch));
        hasChar = true;
    }
    if (hasChar) {
        tokens.push_back(std::move(current));
    }
    return tokens;
}

bool startsWithAscii(const std::wstring& text, const wchar_t* prefix)
{
    const std::size_t len = std::wcslen(prefix);
    return text.size() >= len && text.compare(0, len, prefix) == 0;
}

std::wstring normalizePathPrefix(const std::wstring& raw)
{
    std::wstring out;
    out.reserve(raw.size() + 1);
    for (wchar_t ch : raw) {
        if (ch == L'/') {
            out.push_back(L'\\');
        } else if (ch != L'"') {
            out.push_back(lowerChar(ch));
        }
    }
    while (out.size() > 1 && out.back() == L'\\') {
        if (out.size() == 3 && out[1] == L':') {
            break;
        }
        out.pop_back();
    }
    if (!out.empty() && out.back() != L'\\') {
        out.push_back(L'\\');
    }
    return out;
}

bool parseUnsignedFloat(const std::wstring& text, std::size_t& pos, double& value)
{
    const std::size_t begin = pos;
    bool dotSeen = false;
    while (pos < text.size()) {
        const wchar_t ch = text[pos];
        if (ch >= L'0' && ch <= L'9') {
            ++pos;
        } else if (ch == L'.' && !dotSeen) {
            dotSeen = true;
            ++pos;
        } else {
            break;
        }
    }
    if (pos == begin) {
        return false;
    }
    wchar_t* end = nullptr;
    const std::wstring number = text.substr(begin, pos - begin);
    value = std::wcstod(number.c_str(), &end);
    return end != number.c_str() && std::isfinite(value) && value >= 0.0;
}

bool parseSizeValue(const std::wstring& text, unsigned long long& bytes)
{
    if (text.empty()) {
        return false;
    }
    std::size_t pos = 0;
    double value = 0.0;
    if (!parseUnsignedFloat(text, pos, value)) {
        return false;
    }
    const std::wstring unit = text.substr(pos);
    double multiplier = 1.0;
    if (unit.empty() || unit == L"b") {
        multiplier = 1.0;
    } else if (unit == L"k" || unit == L"kb") {
        multiplier = 1024.0;
    } else if (unit == L"m" || unit == L"mb") {
        multiplier = 1024.0 * 1024.0;
    } else if (unit == L"g" || unit == L"gb") {
        multiplier = 1024.0 * 1024.0 * 1024.0;
    } else if (unit == L"t" || unit == L"tb") {
        multiplier = 1024.0 * 1024.0 * 1024.0 * 1024.0;
    } else {
        return false;
    }
    const double total = value * multiplier;
    if (total >= static_cast<double>(kMaxSize)) {
        bytes = kMaxSize;
    } else {
        bytes = static_cast<unsigned long long>(total + 0.5);
    }
    return true;
}

bool parseSizeCondition(const std::wstring& raw, SearchQuery& query)
{
    std::wstring text = raw;
    if (text.size() >= 2 && text[0] == L'>' && text[1] == L'=') {
        unsigned long long value = 0;
        if (!parseSizeValue(text.substr(2), value)) {
            return false;
        }
        query.hasSizeFilter = true;
        query.sizeMin = std::max(query.sizeMin, value);
        return true;
    }
    if (text.size() >= 2 && text[0] == L'<' && text[1] == L'=') {
        unsigned long long value = 0;
        if (!parseSizeValue(text.substr(2), value)) {
            return false;
        }
        query.hasSizeFilter = true;
        query.sizeMax = std::min(query.sizeMax, value);
        return true;
    }
    if (text.empty()) {
        return false;
    }
    wchar_t op = L'=';
    if (text[0] == L'>' || text[0] == L'<' || text[0] == L'=') {
        op = text[0];
        text.erase(text.begin());
    }
    unsigned long long value = 0;
    if (!parseSizeValue(text, value)) {
        return false;
    }
    query.hasSizeFilter = true;
    if (op == L'>') {
        query.sizeMin = std::max(query.sizeMin, value >= kMaxSize ? kMaxSize : value + 1);
    } else if (op == L'<') {
        query.sizeMax = std::min(query.sizeMax, value == 0 ? 0ULL : value - 1);
    } else if (op == L'=') {
        // Bare `size:10mb` behaves like an inclusive lower bound, matching common
        // search habits ("find files at least this large").
        query.sizeMin = std::max(query.sizeMin, value);
    }
    return true;
}

bool parseDateYmd(const std::wstring& text, std::tm& out)
{
    if (text.size() != 10 || text[4] != L'-' || text[7] != L'-') {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (i == 4 || i == 7) {
            continue;
        }
        if (text[i] < L'0' || text[i] > L'9') {
            return false;
        }
    }
    out = std::tm{};
    out.tm_year = (text[0] - L'0') * 1000 + (text[1] - L'0') * 100 + (text[2] - L'0') * 10 + (text[3] - L'0') -
                  1900;
    out.tm_mon = (text[5] - L'0') * 10 + (text[6] - L'0') - 1;
    out.tm_mday = (text[8] - L'0') * 10 + (text[9] - L'0');
    out.tm_hour = 0;
    out.tm_min = 0;
    out.tm_sec = 0;
    out.tm_isdst = -1;
    return true;
}

std::int64_t localMidnight(std::tm tmValue)
{
    tmValue.tm_hour = 0;
    tmValue.tm_min = 0;
    tmValue.tm_sec = 0;
    tmValue.tm_isdst = -1;
    const std::time_t seconds = std::mktime(&tmValue);
    return seconds <= 0 ? 0 : static_cast<std::int64_t>(seconds);
}

bool parseDateCondition(const std::wstring& raw, std::int64_t nowEpoch, SearchQuery& query)
{
    if (raw.empty()) {
        return false;
    }
    if (raw == L"today") {
        std::time_t now = static_cast<std::time_t>(nowEpoch);
        std::tm local{};
        if (localtime_s(&local, &now) != 0) {
            return false;
        }
        const std::int64_t start = localMidnight(local);
        query.hasDateFilter = true;
        query.dateMin = std::max(query.dateMin, start);
        return true;
    }
    if (raw.size() >= 2 && raw.back() == L'd') {
        std::wstring digits = raw.substr(0, raw.size() - 1);
        if (std::all_of(digits.begin(), digits.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; })) {
            try {
                const long long days = std::stoll(digits);
                query.hasDateFilter = true;
                query.dateMin = std::max(query.dateMin, nowEpoch - days * 86400LL);
                return true;
            } catch (...) {
                return false;
            }
        }
    }
    if (raw.size() >= 2 && raw.back() == L'w') {
        std::wstring digits = raw.substr(0, raw.size() - 1);
        if (std::all_of(digits.begin(), digits.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; })) {
            try {
                const long long weeks = std::stoll(digits);
                query.hasDateFilter = true;
                query.dateMin = std::max(query.dateMin, nowEpoch - weeks * 7LL * 86400LL);
                return true;
            } catch (...) {
                return false;
            }
        }
    }
    wchar_t op = L'=';
    std::wstring value = raw;
    if (!value.empty() && (value[0] == L'>' || value[0] == L'<' || value[0] == L'=')) {
        op = value[0];
        value.erase(value.begin());
    }
    std::tm tmValue{};
    if (!parseDateYmd(value, tmValue)) {
        return false;
    }
    const std::int64_t start = localMidnight(tmValue);
    query.hasDateFilter = true;
    if (op == L'>') {
        query.dateMin = std::max(query.dateMin, start);
    } else if (op == L'<') {
        query.dateMax = std::min(query.dateMax, start);
    } else {
        std::tm next = tmValue;
        next.tm_mday += 1;
        next.tm_isdst = -1;
        const std::time_t nextSeconds = std::mktime(&next);
        const std::int64_t end = nextSeconds <= 0 ? start + 86400 : static_cast<std::int64_t>(nextSeconds);
        query.dateMin = std::max(query.dateMin, start);
        query.dateMax = std::min(query.dateMax, end);
    }
    return true;
}

} // namespace

wchar_t foldSearchChar(wchar_t ch)
{
    return lowerChar(ch);
}

void appendLowerSearch(std::wstring& out, std::wstring_view text)
{
    out.reserve(out.size() + text.size());
    for (wchar_t ch : text) {
        out.push_back(lowerChar(ch));
    }
}

bool containsLower(std::wstring_view haystack, std::wstring_view needle)
{
    if (needle.empty()) {
        return true;
    }
    if (needle.size() > haystack.size()) {
        return false;
    }
    return haystack.find(needle) != std::wstring_view::npos;
}

bool wildcardMatch(const wchar_t* pattern, std::size_t patternLength, const wchar_t* text, std::size_t textLength)
{
    std::size_t pi = 0;
    std::size_t ti = 0;
    std::size_t star = std::wstring::npos;
    std::size_t match = 0;
    while (ti < textLength) {
        if (pi < patternLength && (pattern[pi] == L'?' || pattern[pi] == text[ti])) {
            ++pi;
            ++ti;
        } else if (pi < patternLength && pattern[pi] == L'*') {
            star = pi++;
            match = ti;
        } else if (star != std::wstring::npos) {
            pi = star + 1;
            ti = ++match;
        } else {
            return false;
        }
    }
    while (pi < patternLength && pattern[pi] == L'*') {
        ++pi;
    }
    return pi == patternLength;
}

bool lowerStartsWith(std::wstring_view text, std::wstring_view prefix)
{
    if (prefix.empty()) {
        return true;
    }
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

SearchQuery parseSearchQuery(const std::wstring& text, std::int64_t nowEpoch)
{
    SearchQuery query;
    if (nowEpoch <= 0) {
        nowEpoch = static_cast<std::int64_t>(std::time(nullptr));
    }
    const std::vector<RawToken> tokens = tokenize(text);
    for (const RawToken& token : tokens) {
        if (token.text.empty()) {
            continue;
        }
        if (startsWithAscii(token.text, L"ext:")) {
            const std::wstring values = token.text.substr(4);
            std::size_t start = 0;
            while (start <= values.size()) {
                const std::size_t comma = values.find(L',', start);
                std::wstring ext = values.substr(start, comma == std::wstring::npos ? std::wstring::npos : comma - start);
                if (!ext.empty() && ext.front() == L'.') {
                    ext.erase(ext.begin());
                }
                if (!ext.empty()) {
                    query.extensions.push_back(std::move(ext));
                }
                if (comma == std::wstring::npos) {
                    break;
                }
                start = comma + 1;
            }
            continue;
        }
        if (startsWithAscii(token.text, L"size:")) {
            (void)parseSizeCondition(token.text.substr(5), query);
            continue;
        }
        if (startsWithAscii(token.text, L"date:")) {
            (void)parseDateCondition(token.text.substr(5), nowEpoch, query);
            continue;
        }
        if (startsWithAscii(token.text, L"path:")) {
            const std::wstring raw = token.text.substr(5);
            if (!raw.empty()) {
                query.pathPrefix = normalizePathPrefix(raw);
            }
            continue;
        }
        QueryTerm term;
        term.text = token.text;
        term.wildcard = !token.quoted && (term.text.find(L'*') != std::wstring::npos ||
                                          term.text.find(L'?') != std::wstring::npos);
        query.terms.push_back(std::move(term));
    }
    if (query.hasSizeFilter && query.sizeMin > query.sizeMax) {
        query.sizeMax = 0;
    }
    if (query.hasDateFilter && query.dateMin >= query.dateMax) {
        query.dateMax = query.dateMin;
    }
    return query;
}

std::vector<std::wstring> queryHighlightLiterals(const SearchQuery& query)
{
    std::vector<std::wstring> literals;
    for (const QueryTerm& term : query.terms) {
        if (!term.wildcard) {
            if (!term.text.empty()) {
                literals.push_back(term.text);
            }
            continue;
        }
        std::wstring segment;
        for (wchar_t ch : term.text) {
            if (ch == L'*' || ch == L'?') {
                if (!segment.empty()) {
                    literals.push_back(segment);
                    segment.clear();
                }
            } else {
                segment.push_back(ch);
            }
        }
        if (!segment.empty()) {
            literals.push_back(segment);
        }
    }
    return literals;
}

bool queryExtensionMatches(const SearchQuery& query, const wchar_t* lowerName, std::size_t nameLength,
                           bool isDirectory)
{
    if (query.extensions.empty()) {
        return true;
    }
    if (isDirectory) {
        return false;
    }
    const wchar_t* dot = nullptr;
    for (std::size_t i = nameLength; i > 0; --i) {
        if (lowerName[i - 1] == L'.') {
            dot = lowerName + i - 1;
            break;
        }
    }
    if (dot == nullptr || dot + 1 >= lowerName + nameLength) {
        return false;
    }
    const wchar_t* ext = dot + 1;
    const std::size_t extLength = static_cast<std::size_t>((lowerName + nameLength) - ext);
    for (const std::wstring& pattern : query.extensions) {
        if (pattern.find(L'*') != std::wstring::npos || pattern.find(L'?') != std::wstring::npos) {
            if (wildcardMatch(pattern.data(), pattern.size(), ext, extLength)) {
                return true;
            }
        } else if (pattern.size() == extLength && std::wmemcmp(pattern.data(), ext, extLength) == 0) {
            return true;
        }
    }
    return false;
}

bool queryDateMatches(const SearchQuery& query, std::int64_t modifiedEpoch)
{
    if (!query.hasDateFilter) {
        return true;
    }
    if (modifiedEpoch <= 0) {
        return false;
    }
    return modifiedEpoch >= query.dateMin && modifiedEpoch < query.dateMax;
}

bool queryTextMatches(const SearchQuery& query, std::wstring_view lowerName, std::wstring_view lowerFullPath)
{
    for (const QueryTerm& term : query.terms) {
        const bool pathTerm = term.text.find(L'\\') != std::wstring::npos ||
                              term.text.find(L'/') != std::wstring::npos;
        if (pathTerm) {
            const bool matched = term.wildcard
                                     ? wildcardMatch(term.text.data(), term.text.size(), lowerFullPath.data(),
                                                     lowerFullPath.size())
                                     : containsLower(lowerFullPath, term.text);
            if (!matched) {
                return false;
            }
            continue;
        }
        const bool matched = term.wildcard
                                 ? wildcardMatch(term.text.data(), term.text.size(), lowerName.data(), lowerName.size())
                                 : containsLower(lowerName, term.text);
        if (!matched) {
            return false;
        }
    }
    return true;
}

} // namespace core