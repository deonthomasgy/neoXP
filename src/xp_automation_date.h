// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "win98_time.h"

namespace XpAutomation {
inline constexpr int YearStart(int year)
{
    const int y = year - 1;
    return y * 365 + y / 4 - y / 100 + y / 400;
}

// XP's folder task pane formats local last-modified times as OLE DATEs.
// The fractional part always represents positive time since midnight.
// https://learn.microsoft.com/windows/win32/api/oleauto/nf-oleauto-systemtimetovarianttime
inline bool Date(const Win98Time::SystemTime &time, double &date)
{
    if (time.year < 100 || time.year > 9999 || !time.month || time.month > 12 ||
        time.day > 31 || time.hour > 23 || time.minute > 59 || time.second > 59) return false;
    // OLE normalizes day zero and overflows in short months and drops
    // milliseconds. A midnight before the epoch has a negative day number.
    const int ordinal = YearStart(time.year) + Win98Time::MonthStarts[Win98Time::Leap(time.year)][time.month-1]
                        + time.day - 1;
    if (ordinal < YearStart(100)) return false;
    const int days = ordinal - (YearStart(1900) - 2);
    const double part = (time.hour * 3600 + time.minute * 60 + time.second) / 86400.0;
    date = days < 0 ? days - part : days + part;
    return true;
}

inline bool System(double date, Win98Time::SystemTime &out)
{
    constexpr int base = YearStart(1900) - 2;
    // Compare before casting, so NaNs and infinities are rejected as well.
    if (!(date > YearStart(100) - base - 1 && date < YearStart(10000) - base)) return false;
    int ordinal = base + int(date);
    const double fraction = date - int(date);
    int seconds = int((fraction < 0 ? -fraction : fraction) * 86400 + 0.5);
    if (seconds == 86400) {
        if (++ordinal == YearStart(10000)) return false;
        seconds = 0;
    }
    const int year = int(Win98Time::Years(ordinal)) + 1;
    const int day = ordinal - YearStart(year);
    const auto &starts = Win98Time::MonthStarts[Win98Time::Leap(year)];
    int month = 1;
    while (month < 12 && day >= starts[month]) ++month;
    using W = Win98Time::W;
    out = {W(year), W(month), W((ordinal + 1) % 7), W(day + 1 - starts[month-1]),
           W(seconds / 3600), W(seconds / 60 % 60), W(seconds % 60), 0};
    return true;
}

// Explorer converts the OLE DATE to two DOS WORDs for its folder Details view.
// https://learn.microsoft.com/windows/win32/api/oleauto/nf-oleauto-varianttimetodosdatetime
inline bool Dos(double date, Win98Time::W &day, Win98Time::W &clock)
{
    Win98Time::SystemTime t{};
    if (!System(date, t) || t.year < 1980 || t.year > 2107) return false;
    day = Win98Time::W(((t.year - 1980) << 9) | (t.month << 5) | t.day);
    clock = Win98Time::W((t.hour << 11) | (t.minute << 5) | (t.second / 2));
    return true;
}
inline bool FromDos(Win98Time::W day, Win98Time::W clock, double &date)
{
    using W = Win98Time::W;
    return Date({W((day >> 9) + 1980), W((day >> 5) & 15), 0, W(day & 31),
                 W(clock >> 11), W((clock >> 5) & 63), W((clock & 31) * 2), 0}, date);
}
}
