#pragma once

#include <string>
#include <vector>

namespace core {

struct SensitiveWordBox {
    std::wstring text;
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

struct SensitiveRect {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

// Finds structured privacy-sensitive spans (mobile numbers, ID cards, bank cards,
// landline numbers and e-mail addresses) across OCR word boxes and returns the
// matching regions, merged so each sensitive item becomes one mask rectangle.
std::vector<SensitiveRect> detectSensitiveRegions(
    const std::vector<std::vector<SensitiveWordBox>>& lines);

} // namespace core