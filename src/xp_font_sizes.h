// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>
#include <string_view>
#include <strings.h>
#include <vector>

namespace XpDisplay {
inline constexpr const char *FontKeys[] = {
    R"(SYSTEM\CurrentControlSet\Hardware Profiles\Current\Software\Fonts)",
    R"(SOFTWARE\Microsoft\Windows NT\CurrentVersion\FontDPI)"
};
// The installed SP3 font sets use the VGA and 8514 raster fonts.
// Custom DPI settings use the nearest set and scale the TrueType fonts.
inline constexpr const char *RasterFonts[][4] = {
    {"vgasys.fon","vgafix.fon","vgaoem.fon","sserife.fon"},
    {"8514sys.fon","8514fix.fon","8514oem.fon","sseriff.fon"}
};
inline constexpr bool ValidDpi(unsigned dpi) { return dpi >= 96 && dpi <= 480; }
inline constexpr unsigned FontSet(unsigned dpi) { return dpi > 108 ? 1 : 0; }

// XP ThemeUI enumerates [Font Sizes] from the installed ANSI font.inf.
// Only the section's labels and logical DPI are needed. Never interpret
// installation directives or mutate a font or driver on the guest disk.
struct FontSize { std::string label; unsigned dpi; };

inline std::vector<FontSize> FontSizes(std::string_view inf)
{
    using Text = std::string_view;
    auto same = [](Text a, Text b) { return a.size() == b.size() && !strncasecmp(a.data(),b.data(),a.size()); };
    auto trim = [](Text s) {
        const auto begin = s.find_first_not_of(" \r\t"), end = s.find_last_not_of(" \r\t");
        return begin == Text::npos ? Text{} : s.substr(begin,end-begin+1);
    };
    auto section = [&](Text name, auto entry) {
        bool inside = false;
        for (Text rest = inf; !rest.empty();) {
            const auto n = rest.find('\n');
            Text line = rest.substr(0,n);
            rest.remove_prefix(n == Text::npos ? rest.size() : n+1);
            line = trim(line.substr(0,line.find(';')));
            if (line.empty()) continue;
            if (line.front() == '[') {
                inside = same(line,name);
                continue;
            }
            const auto equals = line.find('=');
            if (!inside || equals == Text::npos) continue;
            const auto key = trim(line.substr(0,equals));
            auto value = trim(line.substr(equals+1));
            if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
                value = value.substr(1,value.size()-2);
            if (!key.empty() && !value.empty()) entry(key,value);
        }
    };
    std::vector<FontSize> sizes;
    if (inf.find('\0') != Text::npos) return sizes;
    section("[Font Sizes]",[&](Text key, Text value) {
        if (sizes.size() >= 32 || key.size() > 255 || value.size() > 3) return;
        unsigned dpi = 0;
        for (char c : value) {
            if (c < '0' || c > '9') return;
            dpi = dpi*10 + (c-'0');
        }
        if (ValidDpi(dpi)) sizes.push_back({std::string(key),dpi});
    });
    section("[Strings]",[&](Text key, Text value) {
        for (auto &size : sizes) {
            const Text label = size.label;
            if (label.size() > 2 && label.front() == '%' && label.back() == '%' &&
                same(label.substr(1,label.size()-2),key) && value.size() < 256) size.label = value;
        }
    });
    return sizes;
}
}
