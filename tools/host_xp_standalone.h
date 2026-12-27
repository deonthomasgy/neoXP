// SPDX-License-Identifier: GPL-2.0-or-later
// XP-only runtime. Transform XP's own SBCS pages to the in-memory
// table layout used by the native converter. No 9x data files are opened.
#pragma once
#include <array>
#include <map>
#include "../src/xp_runtime.h"
#include "../src/pe32.h"
#include "../src/win98_format_message.h"
#include "../src/win98_nls_composite.h"
#include "../src/win98_nls_decompose.h"
namespace HostWindowsData {
inline bool xpCodePage(unsigned page, const Bytes &source, const Bytes &caseTable,
                       const Bytes &classes, const Bytes &sortKey, const Bytes &sortTables,
                       Win98LocalizedBytes<16384> &destination)
{
    Reader xp{source}, casing{caseTable}, ctype{classes}, weights{sortKey}, sort{sortTables};
    const unsigned header = 2 * xp.get(0,2);
    if (header != 26 || xp.get(2,2) != page || xp.get(4,2) != 1) return false;
    const unsigned from = header + 2, words = xp.get(header,2), to = from + 2 * words;
    if ((words != 259 && words != 515) || source.size() != size_t(to) + 65536 ||
        xp.get(from+512,2) != words - 259 || casing.get(0,2) != 1 ||
        ctype.get(0,2) != classes.size() || sortKey.size() != 4 + 4*65536) return false;
    Bytes table(80);
    auto store16 = [&](size_t at, unsigned x) {
        table.at(at) = x;
        table.at(at + 1) = x >> 8;
    };
    auto begin = [&](unsigned index) { store16(4 * index, unsigned(table.size() / 2)); };
    begin(1);
    for (unsigned i = 0; i < 22; ++i) table.push_back(xp.get(4 + i, 1));
    begin(2);
    for (unsigned i = 0; i < 256; ++i) word(table,xp.get(from + 2 * i,2));
    if (xp.get(from + 512,2) == 256) {
        begin(3);
        for (unsigned i = 0; i < 256; ++i) word(table,xp.get(from + 514 + 2 * i,2));
    }
    // A sparse three-level lookup, with identical blocks shared.
    begin(5);
    const unsigned first = unsigned(table.size());
    table.resize(first + 512);
    using Block = std::array<unsigned short,16>;
    std::map<Block,unsigned> blocks;
    auto block = [&](const Block &values) {
        const unsigned where = (unsigned(table.size()) - first) / 2;
        auto result = blocks.emplace(values,where);
        if (result.second) for (unsigned n : values) word(table,n);
        return result.first->second;
    };
    for (unsigned high = 0; high < 256; ++high) {
        Block middle;
        for (unsigned mid = 0; mid < 16; ++mid) {
            Block bytes;
            for (unsigned low = 0; low < 16; ++low)
                bytes[low] = xp.get(to + high * 256 + mid * 16 + low,1);
            middle[mid] = block(bytes);
        }
        store16(first + 2 * high,block(middle));
        if (table.size() > 16384) return false;
    }
    for (unsigned which = 0; which < 2; ++which) {
        begin(6+which);
        const unsigned base = 4 + (which ? 2 * casing.get(2,2) : 0);
        for (unsigned i = 0; i < 256; ++i) {
            const unsigned c = xp.get(from + 2 * i,2);
            const unsigned a = casing.get(base + 2 * (c >> 8),2);
            const unsigned b = casing.get(base + 2 * (a + (c >> 4 & 15)),2);
            const unsigned result = (c + casing.get(base + 2 * (b + (c & 15)),2)) & 65535;
            const unsigned back = xp.get(to + result,1);
            table.push_back(xp.get(from + 2 * back,2) == result ? back : i);
        }
    }
    // Each XP Unicode weight maps to a character in the selected page.
    // The first three sections of SORTTBLS.NLS precede the expansion pairs.
    unsigned offset = 0;
    for (unsigned stride : {4u,4u,32u}) {
        const unsigned count = sort.get(offset,4);
        if (count > 4096) return false;
        offset += 4 + stride * count;
    }
    const unsigned pairs = sort.get(offset,4);
    if (!sort.ok || !pairs || pairs > 256) return false;
    begin(13);
    for (unsigned i=0; i<256; ++i) {
        const unsigned c = xp.get(from + 2*i,2);
        const unsigned weight = weights.get(4 + 4*c,4);
        if ((weight & 0xff00) == 0x200 && (weight & 255) >= pairs) return false;
        dword(table,weight);
    }
    begin(14);
    for (unsigned i=0; i<2*pairs; ++i)
        word(table,xp.get(to + sort.get(offset + 4 + 2*i,2),1));
    begin(15);
    const unsigned base = 2 + ctype.get(2,2);
    for (unsigned i = 0; i < 256; ++i) {
        const unsigned c = xp.get(from + 2 * i,2);
        const unsigned a = ctype.get(base + 2 * (c >> 8),2);
        const unsigned b = ctype.get(base + a + 2 * (c >> 4 & 15),2);
        const unsigned id = ctype.get(base + b + (c & 15),1);
        word(table,ctype.get(4 + 6 * id,2));
    }
    return xp.ok && casing.ok && ctype.ok && weights.ok && sort.ok && codePage(table) && copy(destination,table);
}

// The last two parts of XP's UNICODE.NLS are the decomposition trie and
// composition matrix consumed by the portable single-byte implementation.
// Supply its nonspacing bitmap from XP's CTYPE.NLS C3_NONSPACING flags.
inline bool xpUnicode(const Bytes &data, const Bytes &classes)
{
    Reader r{data}, ctype{classes};
    unsigned at = 0;
    for (unsigned i=0; i<8; ++i) {
        const unsigned words = r.get(at,2);
        if (!words) return false;
        at += 2 * words;
    }
    if (!r.ok || at >= data.size() || data.size() - at > sizeof OriginalUnicodeComposition - 8192)
        return false;
    memcpy(OriginalUnicodeComposition + 8192, data.data()+at, data.size()-at);
    const unsigned base = 2 + ctype.get(2,2);
    for (unsigned c=0; c<65536; ++c) {
        const unsigned first = ctype.get(base + 2 * (c >> 8),2);
        const unsigned second = ctype.get(base + first + 2 * (c >> 4 & 15),2);
        const unsigned id = ctype.get(base + second + (c & 15),1);
        if (ctype.get(8 + 6 * id,2) & 1) OriginalUnicodeComposition[c >> 3] |= 1u << (c & 7);
    }
    Win98NlsComposite::UnicodeTable composition;
    Win98NlsDecompose::UnicodeTable decomposition;
    return ctype.ok && composition.Load(OriginalUnicodeComposition,sizeof OriginalUnicodeComposition) &&
           decomposition.Load(OriginalUnicodeComposition,sizeof OriginalUnicodeComposition);
}

// XP keeps the standard and MDI system menus in USER32 templates 16 and 32.
// Menu 1 is an extended Edit menu. Retain the commands supported by the
// native editor, translating EM_SETSEL to its existing Select All action.
inline bool xpEditMenu(const Bytes &data)
{
    Reader r{data};
    if (r.get(0,2) != 1 || r.get(2,2) != 4 || !(r.get(20,2) & 1)) return false;
    Bytes menu(4);
    word(menu,0x90);
    word(menu,0);
    unsigned at = 22;
    while (r.ok && r.get(at,2)) at += 2;
    at = ((at+5)&~3u) + 4;
    for (unsigned i=0; i<16 && r.ok; ++i) {
        unsigned id = r.get(at+8,4);
        if (r.get(at+12,2)&1 || (id && id!=0xb1 && (id<0x300 || id>0x304))) return false;
        word(menu,id==0xb1 ? 0x80 : 0);
        word(menu,id==0xb1 ? 0x401 : id);
        at += 14;
        unsigned ch;
        do {
            if (!r.ok || menu.size() >= 1024) return false;
            ch = r.get(at,2);
            at += 2;
            word(menu,ch);
        } while (ch);
        if (id==0xb1) return r.ok && copy(OriginalEditMenu,menu);
        at = (at+3)&~3u;
    }
    return false;
}

inline bool xpLocale(const Bytes &data)
{
    Reader r{data};
    const unsigned count = r.get(0,4);
    if (count > 512 || data.size() < 12 + count * 8) return false;
    bool english = false;
    // XP inserts GEOID and larger inline numbers before the variable text.
    // The existing parser already handles offsets relative to the record.
    for (unsigned i = 0; i < count && r.ok; ++i) {
        const unsigned lcid = r.get(12 + 8 * i,4), words = r.get(16 + 8 * i,4);
        if (words > data.size()/2) return false;
        const unsigned base = 2*words;
        if (base < 12 + count * 8 || data.size() - base < 404) return false;
        if (r.get(base + 144,2) != 1252) continue;
        OriginalLocaleIds.push_back(lcid);
        LocaleData item{lcid,{}};
        for (unsigned j = 0; j < sizeof OriginalLocaleTypes / sizeof *OriginalLocaleTypes; ++j) {
            const unsigned type = OriginalLocaleTypes[j];
            unsigned pos = field(r,base,type);
            if (pos >= base + 168 && pos < base + 350) {
                if (type == 9) pos = base + 184;
                else if (type == 10) pos = base + 194;
                else if (type == 11) pos = base + 218;
                else if (type == 4100) pos = base + 206;
                else if (type == 4113) pos = base + 230;
                else pos += 16;
            }
            auto text = localeText(r,pos);
            if (!r.ok || text.size() > 512) return false;
            item.values[j] = keep(std::move(text));
        }
        OriginalLocaleData.push_back(item);
        OriginalLocaleCalendars.push_back({lcid, 1, 0});
        OriginalLanguageNames.push_back({lcid,keep(localeText(r,base + 2 * r.get(base,2)))});
        OriginalCountryNames.push_back({lcid,keep(localeText(r,base + 2 * r.get(base + 8,2)))});
        if (lcid == 0x409) {
            english = true;
            auto text = [&](unsigned index){return keep(localeText(r,base + 2 * r.get(base + 2*index,2)));};
            for (unsigned n=0; n<7; ++n) {
                OriginalCTime[n] = text(38 + (n+6)%7);
                OriginalCTime[n+7] = text(31 + (n+6)%7);
            }
            for (unsigned n=0; n<12; ++n) {
                OriginalCTime[14+n] = text(58+n);
                OriginalCTime[26+n] = text(45+n);
            }
            OriginalCTime[38]=text(24);
            OriginalCTime[39]=text(25);
            OriginalCTime[40]=text(26);
            OriginalCTime[41]=text(29);
            OriginalCTime[42]=text(22);
        }
    }
    return r.ok && english;
}

// FormatMessage reads the installation's system error text, including the
// messages that SC displays for a missing or inaccessible service.
inline bool xpMessages(const Bytes &data)
{
    Pe32::Image kernel;
    if (data.empty() || data.size() > 16*1024*1024 ||
        !kernel.Parse(data.data(),data.size()) || kernel.Arm64()) return false;
    Pe32::Image::ResourceEntry entry;
    if (!kernel.FindResource({11},{1},0x409,entry) && !kernel.FindResource({11},{1},~0u,entry)) return false;
    const unsigned offset = kernel.FileOffset(entry.data);
    if (!entry.size || entry.size > sizeof Win98MessageTable::Data ||
        offset > data.size() || entry.size > data.size()-offset) return false;
    const auto *messages = data.data()+offset;
    Win98FormatMessage::Entry sample;
    if (!Win98FormatMessage::Lookup(messages,entry.size,2,sample) || !sample.bytes) return false;
    memcpy(Win98MessageTable::Data,messages,entry.size);
    Win98MessageTable::Bytes = entry.size;
    Win98MessageTable::Language = entry.language;
    return true;
}

inline bool xpUserResources(const Bytes &data)
{
    Pe32::Image pe;
    if (data.empty() || data.size() > 16*1024*1024 ||
        !pe.Parse(data.data(),data.size()) || pe.Arm64()) return false;
    std::vector<XpRuntime::UserImage> images;
    size_t remaining = 8*1024*1024;
    for (unsigned type : {1u,2u,3u,12u,14u}) {
        const Pe32::Image::ResourceKey key{type};
        for (unsigned i=0; ; ++i) {
            Pe32::Image::ResourceLabel label;
            unsigned error = 0;
            if (!pe.ResourceLabelAt(&key,i,label,&error)) {
                if (error) return false;
                break;
            }
            if (i >= 512) return false;
            if (label.text) continue;
            unsigned size = 0;
            const auto *p = pe.Resource(type,label.id,&size);
            if (!p || !size || size > 1024*1024 || size > remaining) return false;
            if (type == 12 || type == 14) {
                if (size < 6) return false;
                const unsigned n = p[4] | unsigned(p[5]) << 8;
                if (!n || n > (size-6)/14) return false;
            }
            images.push_back({type,label.id,Bytes(p,p+size)});
            remaining -= size;
        }
    }
    if (images.empty()) return false;
    for (unsigned id : {16u,32u,1u}) {
        unsigned size = 0;
        const auto *p = pe.Resource(4,id,&size);
        if (!p || size<8 || size>16384) return false;
        Bytes menu(p,p+size);
        if (id==1) {
            if (!xpEditMenu(menu)) return false;
        } else if (p[0] || p[1] || p[2] || p[3] ||
                   !copy(id==16 ? OriginalSystemMenu1 : OriginalSystemMenu2,menu)) return false;
    }
    XpRuntime::images = std::move(images);
    return true;
}

template<class Read> bool LoadXP(Read read, std::string &error) {
    importIdentity = 14695981039346656037ull;
    auto source = [&](const std::string &name, Bytes &out) {
        error = "Cannot read XP runtime data from " + name;
        if (!read(("C:\\WINDOWS\\system32\\" + name).c_str(), out)) return false;
        identify(out);
        return true;
    };
    Bytes data, casing, ctype, weights, sort;
    if (!source("l_intl.nls",casing) || !source("ctype.nls",ctype) ||
        !source("sortkey.nls",weights) || !source("sorttbls.nls",sort)) return false;
    auto loadPage = [&](unsigned id, auto &page) {
        return source("c_" + std::to_string(id) + ".nls",data) &&
               xpCodePage(id,data,casing,ctype,weights,sort,page);
    };
    if (!loadPage(1252, OriginalCodePage1252) || !loadPage(437, OriginalCodePage437) ||
        !loadPage(850, OriginalCodePage850) || !loadPage(866, OriginalCodePage866)) return false;
    Bytes ansi(OriginalCodePage1252.bytes,OriginalCodePage1252.bytes + OriginalCodePage1252.size);
    Reader cp{ansi};
    for (unsigned i = 0; i < 256; ++i) {
        const unsigned type = cp.get(2 * cp.get(60,4) + 2*i,2);
        OriginalSystemCType[1+i]=type & 0x1ff;
        OriginalCType[1+i] = i < 128 ? type & 0x1ff : 0;
        OriginalGdiAnsiCharset[i] = wide(i);
        OriginalUpper[i] = cp.get(2 * cp.get(24,4) + i,1);
        OriginalLower[i] = cp.get(2 * cp.get(28,4) + i,1);
        if (i >= 128) OriginalAtomUpper[i-128] = OriginalUpper[i];
    }
    for (unsigned i=0; i<256; ++i) OriginalSystemWideType[i+1] = OriginalSystemCType[narrow(i)+1];
    if (!source("unicode.nls",data) || !xpUnicode(data,ctype) ||
        !source("locale.nls",data) || !xpLocale(data)) return false;
    // Win32 object type constants in the order of the host's GDI signatures.
    const unsigned char types[] = {1,2,6,5,7,8,3,3,4,10,0,0,0};
    const unsigned char offsets[] = {0,0x18,0x1a,0,0,0x20,0x1c,0x1e};
    memcpy(OriginalGdiObjectTypes,types,sizeof types);
    memcpy(OriginalGdiCurrentOffsets,offsets,sizeof offsets);
    if (!source("user32.dll",data) || !xpUserResources(data)) return false;
    fprintf(stdout,"neoXP XP-only data loaded, %zu locale records, %zu USER32 resources\n",
            OriginalLocaleData.size(),XpRuntime::images.size());
    return cp.ok;
}
}
