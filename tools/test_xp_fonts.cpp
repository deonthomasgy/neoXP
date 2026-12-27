// SPDX-License-Identifier: GPL-2.0-or-later
// macOS, from the repository root. Pass a private clone of XP SP3's Fonts
// directory to the resulting executable. No installed macOS fonts are used.
// c++ -std=c++17 -DNEO98_RUNTIME_CONTENT -Wl,-dead_strip -framework CoreText
//   -framework CoreGraphics -framework CoreFoundation tools/test_xp_fonts.cpp
//   src/dib_text.cpp src/gdi_font_catalog.cpp -o build/test_xp_fonts
#include "host_xp_fonts.h"
#include <cassert>
#include <fstream>
#include <string>

namespace {
const char *directory;
bool Read(const char *path, unsigned char *&data, unsigned &length)
{
    constexpr char prefix[] = "C:\\WINDOWS\\Fonts\\";
    assert(!std::strncmp(path,prefix,sizeof prefix-1));
    std::ifstream input(std::string(directory)+"/"+(path+sizeof prefix-1),std::ios::ate|std::ios::binary);
    if (!input) return false;
    length = unsigned(input.tellg());
    assert(length && length <= 16u*1024*1024);
    data = static_cast<unsigned char *>(std::malloc(length));
    assert(data && input.seekg(0) && input.read(reinterpret_cast<char *>(data),length));
    return true;
}

const DibText::Font &Match(const char *name, unsigned em, unsigned weight)
{
    unsigned scale=0;
    const auto *face = GdiFonts::Match(name,-int(em),weight,false,1,&scale);
    assert(face && !face->truetype && face->ppem == em && scale == 1);
    const auto &font = face->font;
    assert((font.data[83] | unsigned(font.data[84])<<8) == weight);
    assert(font.Height()-font.data[76] == em);
    assert(font.Index(0) == font.Index('?') && font.Index(' ') == 0);
    auto ink = [&](unsigned char c) {
        const auto i = font.Index(c), offset = font.Bits(i);
        const auto bytes = ((font.Width(i)+7)/8)*font.Height();
        for (unsigned j=0; j<bytes; ++j) if (font.data[offset+j]) return true;
        return false;
    };
    assert(ink('A') && ink('i') && ink(0x85) && !ink(' ')); // CP1252 ellipsis
    return font;
}
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    directory = argv[1];
    HostXpFonts::Install([](const char *,unsigned char *&,unsigned &) { return false; });
    assert(!GdiFonts::Count());
    for (int dpi : {96,120}) {
        Gdi::SetDpi(dpi,dpi,dpi,dpi);
        HostXpFonts::Install(Read);
        for (unsigned size : {11u, 13u}) {
            const auto *symbols = GdiFonts::Match("Marlett",int(size),400,false,2);
            assert(symbols && symbols->ppem==size);
            const auto &f = symbols->font;
            assert(f.data[0x55]==2 && f.Height()==size && f.Ascent()==size);
            for (char c : {'5','6','8','a','y'}) {
                const auto index=f.Index(c);
                assert(f.Width(index)==size);
                unsigned ink=0;
                for (unsigned i=0;i<((size+7)/8)*size;++i) ink+=f.data[f.Bits(index)+i]!=0;
                assert(ink);
            }
        }
        const auto &menu = Match("Tahoma",11,400);
        assert(menu.Height()==13 && menu.Ascent()==11);
        assert(menu.Width(menu.Index('i'))==2 && menu.Width(menu.Index('m'))==8);
        assert(Match("Tahoma",11,700).Width(menu.Index('m'))==11);
        for (const auto &size : XpLuna::sizes)
            for (unsigned i=0; i<6; ++i) {
                const auto &style = XpLuna::fonts[i];
                Match(style.face,Gdi::PointsToPixels(size.points[i]),style.weight);
            }
        Match("Franklin Gothic Medium",18,400);
        Match("Franklin Gothic Medium",19,400);
        assert(!GdiFonts::RoleFace(GdiFonts::SystemRole) && !GdiFonts::Match("MS Sans Serif",0,400,false,1));
        GdiFonts::Reset();
    }
    std::puts("PASS XP SP3 Luna strikes, metrics, weights, CP1252, Marlett symbols, missing files and DPI");
}
