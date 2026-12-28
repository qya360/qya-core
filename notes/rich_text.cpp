#include "notes/rich_text.h"

#include <algorithm>
#include <cwchar>

namespace core {

namespace {

std::vector<unsigned long long> splitNumbers(const std::wstring& part)
{
    std::vector<unsigned long long> values;
    const wchar_t* cursor = part.c_str();
    while (*cursor != L'\0') {
        while (*cursor == L' ' || *cursor == L'\t') {
            ++cursor;
        }
        if (*cursor == L'\0') {
            break;
        }
        wchar_t* end = nullptr;
        const unsigned long long value = std::wcstoull(cursor, &end, 10);
        if (end == cursor) {
            break;
        }
        values.push_back(value);
        cursor = end;
        if (*cursor == L',' || *cursor == L':') {
            ++cursor;
        } else if (*cursor != L' ' && *cursor != L'\t') {
            break;
        }
    }
    return values;
}

} // namespace

std::vector<RichTextSpan> parseRichTextFormat(const std::wstring& encoded)
{
    std::vector<RichTextSpan> spans;
    std::size_t pos = 0;
    while (pos < encoded.size()) {
        std::size_t end = encoded.find(L';', pos);
        if (end == std::wstring::npos) {
            end = encoded.size();
        }
        const std::wstring entry = encoded.substr(pos, end - pos);
        pos = end + 1;
        const std::vector<unsigned long long> values = splitNumbers(entry);
        if (values.size() < 3) {
            continue;
        }
        RichTextSpan span;
        span.start = static_cast<std::size_t>(values[0]);
        span.length = static_cast<std::size_t>(values[1]);
        span.flags = static_cast<unsigned>(values[2]) & 15u;
        if (values.size() > 3) {
            span.fontSize = static_cast<unsigned>(std::min<unsigned long long>(values[3], 48));
        }
        if (values.size() > 4) {
            span.color = static_cast<unsigned>(values[4] & 0xFFFFFFu);
        }
        if (span.length > 0 && (span.flags != 0 || span.fontSize != 0 || span.color != 0)) {
            spans.push_back(span);
        }
    }
    std::sort(spans.begin(), spans.end(),
              [](const RichTextSpan& a, const RichTextSpan& b) { return a.start < b.start; });
    return spans;
}

std::wstring serializeRichTextFormat(const std::vector<RichTextSpan>& spans)
{
    std::wstring out;
    for (const RichTextSpan& span : spans) {
        if (span.length == 0 || ((span.flags & 15u) == 0 && span.fontSize == 0 && span.color == 0)) {
            continue;
        }
        if (!out.empty()) {
            out.push_back(L';');
        }
        out += std::to_wstring(span.start);
        out.push_back(L':');
        out += std::to_wstring(span.length);
        out.push_back(L':');
        out += std::to_wstring(span.flags & 15u);
        if (span.fontSize != 0 || span.color != 0) {
            out.push_back(L':');
            out += std::to_wstring(span.fontSize);
            out.push_back(L':');
            out += std::to_wstring(span.color & 0xFFFFFFu);
        }
    }
    return out;
}

} // namespace core