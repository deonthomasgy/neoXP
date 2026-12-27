// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../src/gdi_display_dpi.h"
#include "../src/gdi_font_catalog.h"
#include "../src/xp_luna_sizes.h"
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

// XP-only Luna fonts. Use the guest's files directly, without registering
// anything with macOS. Only the resulting FNT cells survive initialization.
namespace HostXpFonts {
using Byte = unsigned char;
inline unsigned Word(const Byte *p) { return unsigned(p[0]) << 8 | p[1]; }

// The SP3 faces have a single VDMX group for square pixels. Its extrema
// and hdmx's per-glyph advances include the font's TrueType grid fitting.
struct Table {
    CFDataRef data;
    const Byte *p;
    size_t n;
    Table(CGFontRef font, unsigned tag) : data(CGFontCopyTableForTag(font,tag)),
        p(data ? CFDataGetBytePtr(data) : nullptr), n(data ? CFDataGetLength(data) : 0) {}
    ~Table() { if (data) CFRelease(data); }
    Table(const Table &) = delete;
    Table &operator=(const Table &) = delete;

    void Vertical(unsigned em, int &ascent, int &descent) const
    {
        if (n < 12 || Word(p+2) != 1 || Word(p+4) != 1) return;
        size_t at = Word(p+10);
        if (at+4 > n) return;
        const auto count = Word(p+at);
        at += 4;
        for (unsigned i=0; i<count && at+6<=n; ++i,at+=6)
            if (Word(p+at) == em) {
                ascent = short(Word(p+at+2));
                descent = -short(Word(p+at+4));
                return;
            }
    }
    const Byte *Widths(unsigned em, size_t glyphs) const
    {
        if (n < 8) return nullptr;
        const size_t stride = size_t(Word(p+4))<<16 | Word(p+6);
        if (stride < 2+glyphs || Word(p+2) > (n-8)/stride) return nullptr;
        for (size_t at=8; at<8+Word(p+2)*stride; at+=stride)
            if (p[at] == em) return p+at+2;
        return nullptr;
    }
};

// Match the shell's ANSI text path. Undefined CP1252 slots and missing
// glyphs use the default character instead of macOS font substitution.
inline UniChar Character(unsigned code)
{
    constexpr char16_t controls[] = u"€?‚ƒ„…†‡ˆ‰Š‹Œ?Ž??‘’“”•–—˜™š›œ?žŸ";
    static_assert(sizeof controls / sizeof *controls == 33);
    return code >= 128 && code < 160 ? controls[code-128] : UniChar(code);
}

// XP's Marlett has only a Windows symbol cmap. CoreText substitutes a
// text font for it. Resolve the SP3 symbol repertoire by the original
// face's glyph names. The 35 symbols follow two reserved glyphs.
inline bool MarlettGlyphs(CGFontRef face, CGGlyph (&symbols)[256])
{
    constexpr const char *digits[] = {"zero","one","two","three","four",
                                      "five","six","seven","eight","nine"};
    const auto count = CGFontGetNumberOfGlyphs(face);
    if (count != 37 || CGFontGetUnitsPerEm(face) != 2048) return false;
    for (unsigned c='0'; c<='y'; ++c) {
        if (c>'9' && c<'a') continue;
        const char letter[] = {char(c),0};
        auto label = CFStringCreateWithCString(nullptr,c<='9' ? digits[c-'0'] : letter,
                                               kCFStringEncodingASCII);
        if (!label) return false;
        symbols[c] = CGFontGetGlyphWithGlyphName(face,label);
        CFRelease(label);
        if (!symbols[c] || symbols[c] >= count) return false;
    }
    return true;
}

inline bool Strike(CGFontRef face, CTFontRef font, const char *file, const char *name,
                   unsigned weight, unsigned em, const CGGlyph *symbols = nullptr)
{
    constexpr unsigned first=32, count=256-first, table=148, face_at=table+6*(count+1);
    constexpr unsigned stride=256;
    const auto up = symbols ? CGFloat(em) : CTFontGetAscent(font);
    const auto down = symbols ? CGFloat(0) : CTFontGetDescent(font);
    if (!(up > 0 && up <= 128 && down >= 0 && down <= 128)) return false;
    int ascent = int(std::round(up)), descent = int(std::round(down));
    if (!symbols) Table(face,'VDMX').Vertical(em,ascent,descent);
    const int height = ascent+descent;
    if (ascent <= 0 || descent < 0 || height < int(em) || height > 128) return false;
    const Table hdmx(face,'hdmx');
    const auto glyphs = CGFontGetNumberOfGlyphs(face);
    // CoreText can replace unsupported fonts. Never mix a host glyph map
    // with advances from the supplied guest face.
    if (!glyphs || glyphs > 65535 || (!symbols && glyphs != size_t(CTFontGetGlyphCount(font)))) return false;
    const auto *widths = hdmx.Widths(em,glyphs);
    UniChar chars[count];
    CGGlyph glyph[count]{};
    CGSize advances[count]{};
    if (symbols) {
        std::copy_n(symbols+first,count,glyph);
    } else {
        for (unsigned i=0; i<count; ++i) chars[i]=Character(first+i);
        CTFontGetGlyphsForCharacters(font,chars,glyph,count);
        if (!glyph['?'-first] || glyph['?'-first] >= glyphs) return false;
        for (auto &g : glyph) if (!g || g >= glyphs) g=glyph['?'-first];
    }
    if (!symbols && !widths) {
        CTFontGetAdvancesForGlyphs(font,kCTFontOrientationHorizontal,glyph,advances,count);
        for (auto advance : advances)
            if (!(advance.width >= 0 && advance.width <= stride)) return false;
    }

    std::vector<Byte> pixels(stride*height);
    auto gray = CGColorSpaceCreateDeviceGray();
    if (!gray) return false;
    auto context = CGBitmapContextCreate(pixels.data(),stride,height,8,stride,gray,kCGImageAlphaNone);
    CGColorSpaceRelease(gray);
    if (!context) return false;
    CGContextSetShouldSmoothFonts(context,false);
    CGContextSetShouldAntialias(context,false);
    CGContextSetShouldSubpixelPositionFonts(context,false);
    CGContextSetGrayFillColor(context,1,1);
    if (symbols) {
        CGContextSetFont(context,face);
        CGContextSetFontSize(context,em);
    }

    // FNT 3.0 stores variable-width glyphs in columns of eight pixels,
    // top row first. Measurement and drawing share the same integer widths.
    const unsigned bits = face_at+unsigned(std::strlen(name))+1;
    std::vector<Byte> fnt(bits);
    auto word = [&](unsigned at,unsigned v) { fnt[at]=Byte(v); fnt[at+1]=Byte(v>>8); };
    auto dword = [&](unsigned at,unsigned v) { word(at,v); word(at+2,v>>16); };
    std::memcpy(fnt.data()+face_at,name,bits-face_at);
    const CGPoint baseline{0,CGFloat(descent)};
    unsigned widest=0, letters=0;
    for (unsigned i=0; i<count; ++i) {
        const unsigned code = first+i;
        const unsigned width = symbols ? (glyph[i] ? em : 0) :
                               widths ? widths[glyph[i]] : unsigned(std::round(advances[i].width));
        widest = std::max(widest,width);
        if ((code>='A' && code<='Z') || (code>='a' && code<='z')) letters += width;
        std::fill(pixels.begin(),pixels.end(),0);
        if (symbols) {
            // CTFontDrawGlyphs would address the replacement font.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
            if (glyph[i]) CGContextShowGlyphsAtPositions(context,glyph+i,&baseline,1);
#pragma clang diagnostic pop
        } else CTFontDrawGlyphs(font,glyph+i,&baseline,1,context);
        const unsigned offset = unsigned(fnt.size());
        word(table+6*i,width);
        dword(table+6*i+2,offset);
        fnt.resize(offset+((width+7)/8)*height);
        for (unsigned x=0; x<width; ++x)
            for (int y=0; y<height; ++y)
                if (pixels[y*stride+x]) fnt[offset+(x/8)*height+y] |= Byte(128>>(x&7));
    }
    CGContextRelease(context);
    const unsigned dpi = Gdi::Dpi().logical_y;
    word(0,0x300); dword(2,unsigned(fnt.size()));
    word(0x44,Gdi::DpiMulDiv(em,72,dpi)); word(0x46,dpi); word(0x48,dpi);
    word(0x4a,ascent); word(0x4c,height-em); word(0x53,weight);
    fnt[0x55]=symbols ? 2 : 0; // SYMBOL_CHARSET or ANSI_CHARSET
    word(0x58,height); fnt[0x5a]=symbols ? 0x31 : 0x21;
    word(0x5b,symbols ? em : (letters+26)/52); word(0x5d,widest);
    fnt[0x5f]=first; fnt[0x60]=255; fnt[0x61]=symbols ? 0 : '?'-first;
    word(0x63,(widest+7)/8); dword(0x69,face_at); dword(0x71,bits);
    dword(0x76,2); dword(table+6*count+2,unsigned(fnt.size()));
    return GdiFonts::InstallFnt(file,fnt.data(),unsigned(fnt.size()),true,em);
}

inline void Install(XpLuna::ReadFont read)
{
    // Include the Appearance preview sizes, the fixed-size Start panel
    // labels and the heavier default-menu item.
    auto family = [&](const char *file, CFStringRef expected, const char *name, unsigned weight,
                      const std::vector<int> &sizes) {
        char path[64];
        std::snprintf(path,sizeof path,"C:\\WINDOWS\\Fonts\\%s",file);
        Byte *bytes = nullptr;
        unsigned size = 0;
        if (!read(path,bytes,size)) return;
        auto provider = CGDataProviderCreateWithData(nullptr,bytes,size,
            [](void *,const void *p,size_t) { std::free(const_cast<void *>(p)); });
        if (!provider) { std::free(bytes); return; }
        auto face = CGFontCreateWithDataProvider(provider);
        CGDataProviderRelease(provider);
        if (!face) return;
        auto actual = CGFontCopyPostScriptName(face);
        CGGlyph symbols[256]{};
        // Marlett's symbol-only name table has no CoreText PostScript name.
        const bool supported = expected ? actual && CFEqual(expected,actual) : MarlettGlyphs(face,symbols);
        if (supported) {
            bool done[129]{};
            for (const int em : sizes) {
                if (em<=0 || em>128 || done[em]) continue;
                done[em]=true;
                if (!expected) Strike(face,nullptr,file,name,weight,unsigned(em),symbols);
                else if (auto font = CTFontCreateWithGraphicsFont(face,em,nullptr,nullptr)) {
                    Strike(face,font,file,name,weight,unsigned(em));
                    CFRelease(font);
                }
            }
        }
        if (actual) CFRelease(actual);
        CGFontRelease(face);
    };
    std::vector<int> tahoma{11}, trebuchet;
    for (const auto &size : XpLuna::sizes) {
        trebuchet.push_back(Gdi::PointsToPixels(size.points[0]));
        tahoma.push_back(Gdi::PointsToPixels(size.points[1]));
        tahoma.push_back(Gdi::PointsToPixels(size.points[2]));
    }
    family("marlett.ttf",nullptr,"Marlett",400,{9,10,11,12,13,14,16});
    family("tahoma.ttf",CFSTR("Tahoma"),"Tahoma",400,tahoma);
    if (GdiFonts::Installed("tahoma.ttf"))
        family("tahomabd.ttf",CFSTR("Tahoma-Bold"),"Tahoma",700,tahoma);
    family("trebucbd.ttf",CFSTR("TrebuchetMS-Bold"),"Trebuchet MS",700,trebuchet);
    family("framd.ttf",CFSTR("FranklinGothic-Medium"),"Franklin Gothic Medium",400,{18,19});
}
} // namespace HostXpFonts
