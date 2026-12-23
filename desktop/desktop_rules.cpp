#include "desktop/desktop_rules.h"

#include <algorithm>
#include <cwctype>

namespace core {

namespace {

wchar_t lowerAscii(wchar_t ch)
{
    if (ch >= L'A' && ch <= L'Z') {
        return static_cast<wchar_t>(ch - L'A' + L'a');
    }
    if (ch < 128) {
        return ch;
    }
    return static_cast<wchar_t>(std::towlower(ch));
}

std::wstring lowerCopy(const std::wstring& value)
{
    std::wstring out = value;
    for (wchar_t& ch : out) {
        ch = lowerAscii(ch);
    }
    return out;
}

struct ExtensionEntry {
    const wchar_t* ext;
    std::size_t length;
    FileKind kind;
};

constexpr ExtensionEntry kExtensionTable[] = {
    { L"doc", 3, FileKind::Document },  { L"docx", 4, FileKind::Document }, { L"xls", 3, FileKind::Document },
    { L"xlsx", 4, FileKind::Document }, { L"ppt", 3, FileKind::Document },  { L"pptx", 4, FileKind::Document },
    { L"pdf", 3, FileKind::Document },  { L"txt", 3, FileKind::Document },  { L"md", 2, FileKind::Document },
    { L"rtf", 3, FileKind::Document },  { L"csv", 3, FileKind::Document },  { L"wps", 3, FileKind::Document },
    { L"odt", 3, FileKind::Document },  { L"ods", 3, FileKind::Document },
    { L"zip", 3, FileKind::Archive },   { L"rar", 3, FileKind::Archive },   { L"7z", 2, FileKind::Archive },
    { L"tar", 3, FileKind::Archive },   { L"gz", 2, FileKind::Archive },    { L"bz2", 3, FileKind::Archive },
    { L"xz", 2, FileKind::Archive },
    { L"png", 3, FileKind::Image },     { L"jpg", 3, FileKind::Image },     { L"jpeg", 4, FileKind::Image },
    { L"gif", 3, FileKind::Image },     { L"bmp", 3, FileKind::Image },     { L"webp", 4, FileKind::Image },
    { L"psd", 3, FileKind::Image },     { L"svg", 3, FileKind::Image },     { L"ico", 3, FileKind::Image },
    { L"tif", 3, FileKind::Image },     { L"tiff", 4, FileKind::Image },
    { L"mp4", 3, FileKind::Video },     { L"avi", 3, FileKind::Video },     { L"mkv", 3, FileKind::Video },
    { L"mov", 3, FileKind::Video },     { L"wmv", 3, FileKind::Video },     { L"flv", 3, FileKind::Video },
    { L"rmvb", 4, FileKind::Video },    { L"webm", 4, FileKind::Video },
    { L"mp3", 3, FileKind::Audio },     { L"wav", 3, FileKind::Audio },     { L"flac", 4, FileKind::Audio },
    { L"aac", 3, FileKind::Audio },     { L"m4a", 3, FileKind::Audio },     { L"ogg", 3, FileKind::Audio },
    { L"wma", 3, FileKind::Audio },
};

FileKind kindFromExtensionView(const wchar_t* ext, std::size_t length)
{
    if (length < 2 || length > 4) {
        return FileKind::Other;
    }
    const wchar_t first = lowerAscii(ext[0]);
    for (const ExtensionEntry& entry : kExtensionTable) {
        if (entry.length != length || entry.ext[0] != first) {
            continue;
        }
        bool equal = true;
        for (std::size_t i = 1; i < length; ++i) {
            if (lowerAscii(ext[i]) != entry.ext[i]) {
                equal = false;
                break;
            }
        }
        if (equal) {
            return entry.kind;
        }
    }
    return FileKind::Other;
}

} // namespace

FileKind classifyDesktopItem(const DesktopItem& item)
{
    const std::wstring ext = lowerCopy(item.extension);
    if (ext == L"lnk") {
        return FileKind::Shortcut;
    }
    if (ext == L"url") {
        return FileKind::Url;
    }
    if (item.isDirectory) {
        return FileKind::Directory;
    }
    return kindFromExtensionView(ext.data(), ext.size());
}

FileKind classifyFileName(std::wstring_view fileName, bool isDirectory)
{
    if (isDirectory) {
        return FileKind::Directory;
    }
    const std::size_t dot = fileName.find_last_of(L'.');
    if (dot == std::wstring_view::npos || dot + 1 >= fileName.size()) {
        return FileKind::Other;
    }
    const wchar_t* ext = fileName.data() + dot + 1;
    const std::size_t length = fileName.size() - dot - 1;
    if (length == 3 && lowerAscii(ext[0]) == L'l' && lowerAscii(ext[1]) == L'n' && lowerAscii(ext[2]) == L'k') {
        return FileKind::Shortcut;
    }
    if (length == 3 && lowerAscii(ext[0]) == L'u' && lowerAscii(ext[1]) == L'r' && lowerAscii(ext[2]) == L'l') {
        return FileKind::Url;
    }
    return kindFromExtensionView(ext, length);
}

bool kindMatchesSearchCategory(FileKind kind, std::uint32_t category)
{
    switch (category) {
    case 0:
        return true;
    case 1:
        return kind == FileKind::Document;
    case 2:
        return kind == FileKind::Image;
    case 3:
        return kind == FileKind::Archive;
    case 4:
        return kind == FileKind::Video;
    case 5:
        return kind == FileKind::Audio;
    case 6:
        return kind == FileKind::Directory;
    case 7:
        return kind != FileKind::Document && kind != FileKind::Image && kind != FileKind::Archive &&
               kind != FileKind::Video && kind != FileKind::Audio && kind != FileKind::Directory;
    default:
        return true;
    }
}

const wchar_t* fileKindLabel(FileKind kind)
{
    switch (kind) {
    case FileKind::Directory:
        return L"目录";
    case FileKind::Document:
        return L"文档";
    case FileKind::Archive:
        return L"压缩包";
    case FileKind::Image:
        return L"图片";
    case FileKind::Shortcut:
        return L"快捷方式";
    case FileKind::Url:
        return L"网址";
    case FileKind::Video:
        return L"视频";
    case FileKind::Audio:
        return L"音频";
    case FileKind::Other:
    default:
        return L"其它";
    }
}

std::vector<int> computeDesktopOrder(const std::vector<DesktopItem>& items, int organizeMode,
                                     const std::array<bool, kFileKindCount>& typeRules)
{
    std::vector<int> order;
    order.reserve(items.size());
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        if (items[static_cast<std::size_t>(i)].isSystem) {
            order.push_back(i);
        }
    }

    std::vector<int> rest;
    rest.reserve(items.size());
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        if (!items[static_cast<std::size_t>(i)].isSystem) {
            rest.push_back(i);
        }
    }

    auto byCreated = [&items](int a, int b) {
        const DesktopItem& ia = items[static_cast<std::size_t>(a)];
        const DesktopItem& ib = items[static_cast<std::size_t>(b)];
        if (ia.createdTime != ib.createdTime) {
            return ia.createdTime < ib.createdTime;
        }
        const int cmp = _wcsicmp(ia.name.c_str(), ib.name.c_str());
        if (cmp != 0) {
            return cmp < 0;
        }
        return ia.originalIndex < ib.originalIndex;
    };

    if (organizeMode == static_cast<int>(OrganizeMode::Default) ||
        organizeMode == static_cast<int>(OrganizeMode::CustomPartition)) {
        std::stable_sort(rest.begin(), rest.end(), byCreated);
    } else {
        auto effectiveKind = [&typeRules](const DesktopItem& item) {
            const FileKind kind = classifyDesktopItem(item);
            const int index = static_cast<int>(kind);
            if (kind != FileKind::Other && !typeRules[static_cast<std::size_t>(index)]) {
                return FileKind::Other;
            }
            return kind;
        };
        std::stable_sort(rest.begin(), rest.end(), [&](int a, int b) {
            const DesktopItem& ia = items[static_cast<std::size_t>(a)];
            const DesktopItem& ib = items[static_cast<std::size_t>(b)];
            const int ka = static_cast<int>(effectiveKind(ia));
            const int kb = static_cast<int>(effectiveKind(ib));
            if (ka != kb) {
                return ka < kb;
            }
            return byCreated(a, b);
        });
    }

    order.insert(order.end(), rest.begin(), rest.end());
    return order;
}

} // namespace core