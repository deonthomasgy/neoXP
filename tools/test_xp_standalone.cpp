// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise XP-only data validation with synthetic inputs, no guest files.
#include "host_windows_data.h"
#include "xp_shared_data.h"
#include "xp_wallpaper.h"
#include <cassert>
#include <cstdio>

int main()
{
    using namespace HostWindowsData;
    char16_t picture[260]{};
    using XpDisplay::PreviewPicture;
    assert(PreviewPicture(u"\ufeff\"file:///C:/WINDOWS/Web/Wallpaper/Moon%20flower.jpg\"",picture));
    assert(std::u16string_view(picture) == u"C:\\WINDOWS\\Web\\Wallpaper\\Moon flower.jpg");
    assert(!PreviewPicture(u"\ufeff\"https://example.org/picture.jpg\"",picture));
    assert(!PreviewPicture(u"\ufeff\"file:///C:/WINDOWS/Web/Wallpaper/../other.jpg\"",picture));
    assert(!PreviewPicture(u"\ufeff\"file:///C:/WINDOWS/Web/Wallpaper/other.jpg.exe\"",picture));
    assert(!PreviewPicture(u"\ufeff\"file:///C:/WINDOWS/Web/Wallpaper/Autumn.jpg",picture));
    const XpNt::SharedClock clock(71, 429496730ull, 0x1122334455667788ull, -240);
    assert(clock.tick == 71 && clock.multiplier == (1u << 24));
    assert(clock.interrupts.low == 4 && clock.interrupts.high1 == 1 && clock.interrupts.high2 == 1);
    assert(clock.system.low == 0x55667788 && clock.system.high1 == 0x11223344);
    assert(clock.bias.high1 == unsigned((-240 * 600000000ull) >> 32));
    const XpNt::SharedPage shared(XpNt::version);
    assert(shared.words[0x26c/4] == 5 && shared.words[0x270/4] == 1);
    assert(shared.words[0x30/4] == 0x003a0043);
    Win98LocalizedBytes<16384> page{};
    for (unsigned size : {0u, 1u, 12u, 26u, 1024u, 65536u}) {
        Bytes empty(size);
        assert(!xpMessages(empty));
        assert(!xpUserResources(empty));
        assert(!xpCodePage(1252, empty, empty, empty, empty, empty, page));
        assert(!xpLocale(empty));
        assert(!xpUnicode(empty, empty));
    }
    // A character table must contain both the forward and reverse mappings.
    Bytes truncated(546);
    truncated[0] = 13;
    truncated[2] = 0xe4;
    truncated[3] = 4;
    truncated[4] = 1;
    truncated[26] = 3;
    truncated[27] = 1;
    assert(!xpCodePage(1252, truncated, {}, {}, {}, {}, page));
    // A locale directory offset must be in range before conversion to bytes.
    Bytes locale(2048);
    locale[0] = 1;
    memset(locale.data() + 16, 255, 4);
    assert(!xpLocale(locale));
    // A DOS signature alone does not identify an XP resource.
    Bytes module(128);
    module[0] = 'M';
    module[1] = 'Z';
    assert(!xpUserResources(module));
    assert(!xpMessages(module));
    unsigned char table[16] = {1,0,0,0, 2,0,0,0, 2,0,0,0, 255,255,255,255};
    Win98FormatMessage::Entry entry;
    assert(!Win98FormatMessage::Lookup(table,sizeof table,2,entry));
    assert(XpRuntime::images.empty());
    // Missing XP inputs fail early. Never try legacy files as an alternative.
    std::string error;
    unsigned reads = 0;
    assert(!LoadXP([&](const char *path, Bytes &) {
        ++reads;
        assert(!strcmp(path, "C:\\WINDOWS\\system32\\l_intl.nls"));
        return false;
    }, error));
    assert(reads == 1 && error.find("l_intl.nls") != std::string::npos);
    puts("PASS missing and truncated XP data checks");
}
