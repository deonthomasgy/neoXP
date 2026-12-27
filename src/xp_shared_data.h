// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "xp_nt_version.h"

namespace XpNt {
// User-mode view of the NT 5.1 x86 KUSER_SHARED_DATA page. XP programs
// read these fields directly, including when painting the shell desktop.
// Offsets are specific to this ABI. Do not use the host's native layout.
inline constexpr unsigned UserPage = 0x7ffe0000;
struct SharedClock {
    unsigned tick, multiplier = 1u << 24; // one millisecond per tick
    struct Time {
        unsigned low, high1, high2;
        Time(unsigned long long t) : low(unsigned(t)), high1(unsigned(t >> 32)), high2(high1) {}
    } interrupts, system, bias;
    SharedClock(unsigned ms, unsigned long long elapsed, unsigned long long utc, int minutes)
        : tick(ms), interrupts(elapsed * 10), system(utc), bias(minutes * 600000000ll) {}
};
static_assert(sizeof(SharedClock) == 0x2c);

struct SharedPage {
    unsigned words[1024]{};
    explicit SharedPage(const Version &v) {
        words[0x2c/4] = 0x014c014c; // first and last supported PE machine are i386
        constexpr char root[] = "C:\\WINDOWS";
        for (unsigned i=0; root[i]; ++i)
            words[0x30/4 + i/2] |= unsigned(root[i]) << (16 * (i & 1));
        words[0x264/4] = v.product_type;
        words[0x268/4] = 1; // ProductTypeIsValid
        words[0x26c/4] = v.major;
        words[0x270/4] = v.minor;
        words[0x2d0/4] = v.suite;
    }
};
static_assert(sizeof(SharedPage) == 4096);
}
