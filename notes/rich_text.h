#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace core {

// Style bits stored in NoteItem::bodyFormat; numeric values match ui::TextFormatFlag.
enum RichTextFlag : unsigned {
    kRichTextBold = 1u,
    kRichTextItalic = 2u,
    kRichTextUnderline = 4u,
    kRichTextStrike = 8u,
};

struct RichTextSpan {
    std::size_t start = 0;
    std::size_t length = 0;
    unsigned flags = 0;
    unsigned fontSize = 0; // 0 = theme base size
    unsigned color = 0;    // 0xRRGGBB, 0 = default color
};

// Compact encoding: "start:length:flags;start:length:flags".
std::vector<RichTextSpan> parseRichTextFormat(const std::wstring& encoded);
std::wstring serializeRichTextFormat(const std::vector<RichTextSpan>& spans);

} // namespace core