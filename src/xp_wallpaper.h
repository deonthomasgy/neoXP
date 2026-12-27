// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string_view>

namespace XpDisplay {
// XP writes a tiny UTF-16 preview document for non-BMP wallpaper. Read
// only an installed still image reference. Do not render markup, resolve
// network URLs or let a document choose a directory or another file type.
inline bool PreviewPicture(std::u16string_view document, char16_t (&path)[260])
{
    constexpr std::u16string_view url = u"file:///C:/WINDOWS/Web/Wallpaper/";
    constexpr std::u16string_view directory = u"C:\\WINDOWS\\Web\\Wallpaper\\";
    if (document.empty() || document.size() > 1024 || document[0] != 0xfeff) return false;
    const auto start = document.find(url);
    if (start == document.npos || !start || document[start-1] != u'"') return false;
    const auto image = document.substr(start + url.size());
    const auto end = image.find(u'"');
    if (end == image.npos || end <= 4 || end + directory.size() >= 260 ||
        image.substr(end-4,4) != u".jpg") return false;
    unsigned n = unsigned(directory.copy(path,directory.size()));
    for (unsigned i = 0; i < end-4; ++i) {
        auto ch = image[i];
        if (image.substr(i,3) == u"%20") { ch = ' '; i += 2; }
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == ' ' || ch == '-' || ch == '_')) return false;
        path[n++] = ch;
    }
    for (auto ch : u".jpg") path[n++] = ch;
    return true;
}
}
