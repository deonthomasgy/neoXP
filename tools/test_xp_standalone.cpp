// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise XP-only data validation with synthetic inputs, no guest files.
#include "host_windows_data.h"
#include <cassert>
#include <cstdio>

int main()
{
    using namespace HostWindowsData;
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
