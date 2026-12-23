#include "privacy/sensitive_detector.h"

#include <algorithm>
#include <cstddef>

namespace core {
namespace {

bool isDigit(wchar_t ch)
{
    return ch >= L'0' && ch <= L'9';
}

bool isAsciiAlpha(wchar_t ch)
{
    return (ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z');
}

wchar_t lowerAscii(wchar_t ch)
{
    if (ch >= L'A' && ch <= L'Z') {
        return static_cast<wchar_t>(ch - L'A' + L'a');
    }
    return ch;
}

bool isEmailLocalChar(wchar_t ch)
{
    return isAsciiAlpha(ch) || isDigit(ch) || ch == L'.' || ch == L'_' || ch == L'%' || ch == L'+' ||
           ch == L'-';
}

bool isEmailDomainChar(wchar_t ch)
{
    return isAsciiAlpha(ch) || isDigit(ch) || ch == L'.' || ch == L'-';
}

struct CharRef {
    wchar_t ch = 0;
    std::size_t word = 0;
};

struct Span {
    std::size_t begin = 0;
    std::size_t end = 0; // exclusive
};

SensitiveRect rectOfSpan(const std::vector<CharRef>& chars, const std::vector<SensitiveWordBox>& words,
                         const Span& span)
{
    SensitiveRect rect{ 0, 0, 0, 0 };
    bool hasRect = false;
    std::size_t lastWord = static_cast<std::size_t>(-1);
    for (std::size_t i = span.begin; i < span.end && i < chars.size(); ++i) {
        const std::size_t wi = chars[i].word;
        if (wi == lastWord || wi >= words.size()) {
            continue;
        }
        lastWord = wi;
        const SensitiveWordBox& box = words[wi];
        if (!hasRect) {
            rect = SensitiveRect{ box.left, box.top, box.right, box.bottom };
            hasRect = true;
        } else {
            rect.left = std::min(rect.left, box.left);
            rect.top = std::min(rect.top, box.top);
            rect.right = std::max(rect.right, box.right);
            rect.bottom = std::max(rect.bottom, box.bottom);
        }
    }
    return rect;
}

bool rectsNear(const SensitiveRect& a, const SensitiveRect& b)
{
    constexpr int kGap = 3;
    return a.left <= b.right + kGap && b.left <= a.right + kGap && a.top <= b.bottom + kGap &&
           b.top <= a.bottom + kGap;
}

SensitiveRect mergeRect(const SensitiveRect& a, const SensitiveRect& b)
{
    return SensitiveRect{ std::min(a.left, b.left), std::min(a.top, b.top), std::max(a.right, b.right),
                          std::max(a.bottom, b.bottom) };
}

bool allDigits(const std::wstring& text)
{
    for (wchar_t ch : text) {
        if (!isDigit(ch)) {
            return false;
        }
    }
    return !text.empty();
}

std::vector<SensitiveRect> detectLine(const std::vector<SensitiveWordBox>& words)
{
    std::vector<SensitiveRect> regions;

    std::vector<CharRef> chars;
    for (std::size_t wi = 0; wi < words.size(); ++wi) {
        for (wchar_t raw : words[wi].text) {
            if (raw == L' ' || raw == L'\t' || raw == L'\u3000') {
                continue;
            }
            if (raw >= 0xFF10 && raw <= 0xFF19) {
                raw = static_cast<wchar_t>(L'0' + (raw - 0xFF10));
            }
            chars.push_back(CharRef{ lowerAscii(raw), wi });
        }
    }
    const std::size_t n = chars.size();
    if (n == 0) {
        return regions;
    }

    // E-mail addresses: local@domain.tld. Mask the whole token to keep both the
    // account name and the mail domain private.
    for (std::size_t i = 0; i < n; ++i) {
        if (chars[i].ch != L'@' || i == 0) {
            continue;
        }
        std::size_t left = i;
        while (left > 0 && isEmailLocalChar(chars[left - 1].ch)) {
            --left;
        }
        std::size_t right = i + 1;
        while (right < n && isEmailDomainChar(chars[right].ch)) {
            ++right;
        }
        if (left == i || right <= i + 1) {
            continue;
        }
        std::size_t lastDot = right;
        for (std::size_t k = i + 1; k < right; ++k) {
            if (chars[k].ch == L'.') {
                lastDot = k;
            }
        }
        if (lastDot == right || lastDot <= i + 1 || right - lastDot - 1 < 2) {
            continue;
        }
        bool tldAlpha = true;
        for (std::size_t k = lastDot + 1; k < right; ++k) {
            if (!isAsciiAlpha(chars[k].ch)) {
                tldAlpha = false;
                break;
            }
        }
        if (!tldAlpha) {
            continue;
        }
        SensitiveRect rect = rectOfSpan(chars, words, Span{ left, right });
        if (rect.right > rect.left && rect.bottom > rect.top) {
            regions.push_back(rect);
        }
    }

    // Digit runs: 11-digit mobile, 18-char ID card (with optional X), 16-19 digit
    // bank card and dashed landline numbers.
    for (std::size_t i = 0; i < n;) {
        if (!isDigit(chars[i].ch)) {
            ++i;
            continue;
        }
        std::size_t j = i;
        std::wstring digits;
        bool hadDash = false;
        while (j < n) {
            const wchar_t ch = chars[j].ch;
            if (isDigit(ch)) {
                digits.push_back(ch);
                ++j;
                continue;
            }
            if (ch == L'-' && !digits.empty() && j + 1 < n && isDigit(chars[j + 1].ch)) {
                hadDash = true;
                ++j;
                continue;
            }
            break;
        }
        if (digits.size() == 17 && j < n && chars[j].ch == L'x') {
            digits.push_back(L'X');
            ++j;
        }

        bool sensitive = false;
        if (digits.size() == 11 && digits[0] == L'1' && digits[1] >= L'3' && digits[1] <= L'9') {
            sensitive = true;
        } else if (digits.size() == 18 && (allDigits(digits) || digits.back() == L'X')) {
            sensitive = true;
        } else if (digits.size() >= 16 && digits.size() <= 19 && allDigits(digits)) {
            sensitive = true;
        } else if (hadDash && digits.size() >= 10 && digits.size() <= 12 && digits[0] == L'0') {
            sensitive = true;
        }

        if (sensitive) {
            SensitiveRect rect = rectOfSpan(chars, words, Span{ i, j });
            if (rect.right > rect.left && rect.bottom > rect.top) {
                regions.push_back(rect);
            }
        }
        i = j;
    }

    // Merge overlapping tokens on the same OCR line (for example an e-mail that
    // also contains a long digit run). Regions from different lines stay separate.
    bool mergedAny = true;
    while (mergedAny) {
        mergedAny = false;
        for (std::size_t a = 0; a < regions.size() && !mergedAny; ++a) {
            for (std::size_t b = a + 1; b < regions.size(); ++b) {
                if (rectsNear(regions[a], regions[b])) {
                    regions[a] = mergeRect(regions[a], regions[b]);
                    regions.erase(regions.begin() + static_cast<std::ptrdiff_t>(b));
                    mergedAny = true;
                    break;
                }
            }
        }
    }
    return regions;
}

} // namespace

std::vector<SensitiveRect> detectSensitiveRegions(
    const std::vector<std::vector<SensitiveWordBox>>& lines)
{
    std::vector<SensitiveRect> all;
    for (const auto& line : lines) {
        const std::vector<SensitiveRect> found = detectLine(line);
        all.insert(all.end(), found.begin(), found.end());
    }
    std::sort(all.begin(), all.end(), [](const SensitiveRect& a, const SensitiveRect& b) {
        return a.top != b.top ? a.top < b.top : a.left < b.left;
    });
    return all;
}

} // namespace core