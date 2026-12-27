// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise XP Explorer's OLE date and property adapters with guest-sized
// arguments and memory. A DATE is passed by value in two x86 stack slots.
#include "api_name.h"
#include "xp_automation_date.h"
#include <cassert>
#include <cstring>
#include <limits>

using Win98Time::SystemTime;
using Win98Time::W;

struct Guest {
    unsigned char bytes[256]{};
    unsigned clears = 0;
    struct {
        bool Access(unsigned p, unsigned n, bool) { return p && p < 256 && n <= 256-p; }
    } virtual_memory;
    bool Read(unsigned p, void *data, unsigned n) {
        if (!virtual_memory.Access(p,n,false)) return false;
        memcpy(data,bytes+p,n);
        return true;
    }
    bool Store(unsigned p, const void *data, unsigned n) {
        if (!virtual_memory.Access(p,n,true)) return false;
        memcpy(bytes+p,data,n);
        return true;
    }
    void Free(unsigned) { assert(false); }
    void Call(unsigned, const unsigned *, unsigned) { assert(false); }
    unsigned XpExplorerApi(ApiName name, const unsigned *a) {
        switch (name.id) {
#include "x86_xp_variant.inc"
        API_CASE("VariantClear") {
            ++clears;
            memset(bytes+a[0],0,16);
            return 0;
        }
        default: assert(false);
        }
    }
};

static void calendar()
{
    using namespace XpAutomation;
    double date = 0;
    SystemTime t{};
    assert(Date({1899,12,0,30,0,0,0,0},date) && date == 0);
    assert(Date({1900,1,0,1,12,0,0,999},date) && date == 2.5);
    assert(Date({1899,12,0,29,6,0,0,0},date) && date == -1.25);
    assert(System(date,t) && t.day == 29 && t.month == 12 && t.year == 1899 &&
           t.hour == 6 && t.weekday == 5);
    assert(System(-0.25,t) && t.day == 30 && t.hour == 6 && t.weekday == 6);
    assert(Date({2000,2,0,29,0,0,0,0},date) && date == 36585);
    assert(Date({2001,2,0,29,0,0,0,0},date) && System(date,t) && t.month == 3 && t.day == 1);
    assert(Date({2001,1,0,0,0,0,0,0},date) && System(date,t) && t.year == 2000 && t.day == 31);
    assert(Date({9999,12,0,31,0,0,0,0},date) && date == 2958465);
    assert(!Date({100,1,0,0,0,0,0,0},date) && !Date({99,1,0,1,0,0,0,0},date));
    assert(!Date({2000,13,0,1,0,0,0,0},date) && !Date({2000,1,0,32,0,0,0,0},date));
    assert(!Date({2000,1,0,1,24,0,0,0},date) && !Date({2000,1,0,1,1,60,0,0},date));
    assert(!System(2958466,t) && !System(-657435,t));
    assert(!System(std::numeric_limits<double>::quiet_NaN(),t));
    assert(!System(std::numeric_limits<double>::infinity(),t));
    assert(System(2.9999999,t) && t.day == 2 && t.hour == 0 && t.second == 0);
    W d, h;
    assert(!Dos(2.5,d,h) && !Dos(2958465,d,h));
    assert(!FromDos(0,0,date) && !FromDos(33,0xffff,date));
    // All Gregorian century boundaries, normal days and leap days including
    // the DOS range. Include a nonzero time to test fractional rounding.
    for (W y = 100; y <= 9999; ++y) {
        const auto &start = Win98Time::MonthStarts[Win98Time::Leap(y)];
        for (W m = 1; m <= 12; ++m) {
            const W day = W(start[m] - start[m-1]);
            assert(Date({y,m,0,day,23,59,59,0},date) && System(date,t));
            assert(t.year == y && t.month == m && t.day == day &&
                   t.hour == 23 && t.minute == 59 && t.second == 59 && t.milliseconds == 0);
            assert(Dos(date,d,h) == (y >= 1980 && y <= 2107));
            if (y >= 1980 && y <= 2107) {
                assert(FromDos(d,h,date) && System(date,t) && t.second == 58 &&
                       t.year == y && t.month == m && t.day == day);
            }
        }
    }
}

int main()
{
    calendar();
    Guest g;
    const SystemTime leap = {2000,2,2,29,13,2,4,0};
    assert(g.Store(16,&leap,16));
    unsigned a[] = {16,47,0,0};
    assert(g.XpExplorerApi("SystemTimeToVariantTime",a));
    assert(g.Read(47,a,8));
    a[2] = 64;
    assert(g.XpExplorerApi("VariantTimeToSystemTime",a));
    assert(!memcmp(g.bytes+64,&leap,16));
    a[2] = 89;
    a[3] = 91;
    assert(g.XpExplorerApi("VariantTimeToDosDateTime",a));
    W day, clock;
    assert(g.Read(89,&day,2) && g.Read(91,&clock,2));
    assert(day == (20<<9 | 2<<5 | 29) && clock == (13<<11 | 2<<5 | 2));
    a[3] = 255;
    assert(!g.XpExplorerApi("VariantTimeToDosDateTime",a));
    const unsigned dos[] = {day,clock,96};
    assert(g.XpExplorerApi("DosDateTimeToVariantTime",dos) && !memcmp(g.bytes+96,g.bytes+47,8));
    const unsigned invalid[] = {249,96,0,0};
    assert(!g.XpExplorerApi("SystemTimeToVariantTime",invalid));
    unsigned v[4]{};
    auto convert = [&](unsigned from, unsigned data, unsigned to, unsigned out = 128) {
        const unsigned source[] = {from,0,data,0};
        const unsigned change[] = {out,112,0,to};
        assert(g.Store(112,source,16));
        const unsigned hr = g.XpExplorerApi("VariantChangeType",change);
        if (!hr) assert(g.Read(out,v,16) && v[0] == to);
        return hr;
    };
    assert(!convert(3,75,19) && v[2] == 75);
    assert(!convert(19,75,19) && v[2] == 75);
    assert(!convert(11,0xffff,19,112) && v[2] == ~0u);
    assert(!convert(11,0,19) && !v[2]);
    assert(!convert(3,1,11) && v[2] == 0xffff);
    const unsigned cleared = g.clears;
    assert(convert(1,0,8) == 0x80020005);
    assert(convert(3,~0u,19) == 0x8002000a);
    assert(convert(19,~0u,3) == 0x8002000a);
    assert(g.XpExplorerApi("VariantChangeType",invalid) == 0x80070057);
    assert(g.clears == cleared);
}
