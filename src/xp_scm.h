// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace XpScm {
// Per guest process. Handles name a slot and a generation, never a native
// pointer or an operating-system handle. target zero denotes the manager,
// otherwise target is the service's one-based index in the imported table.
struct Handles {
    static constexpr unsigned Tag = 0x6d000000;
    struct Slot {
        unsigned generation, access, target;
        bool open;
    };
    Slot slots[256];

    unsigned Open(unsigned target, unsigned access)
    {
        for (unsigned i = 0; i < 256; ++i) {
            Slot &s = slots[i];
            if (s.open || s.generation == 65535) continue;
            s = {s.generation + 1, access, target, true};
            return Tag | (s.generation << 8) | i;
        }
        return 0;
    }
    Slot *Lookup(unsigned token)
    {
        Slot &s = slots[token & 255];
        return s.open && token == (Tag | (s.generation << 8) | (token & 255)) ? &s : nullptr;
    }
};

constexpr unsigned Connect = 1, Enumerate = 4, QueryLock = 0x10;
constexpr unsigned QueryConfig = 1, QueryStatus = 4, EnumerateDependents = 8, Interrogate = 0x80;
constexpr unsigned ReadControl = 0x20000;

inline bool ReadAccess(bool manager, unsigned &access)
{
    // OpenSCManager grants CONNECT implicitly. Generic write/execute and
    // ALL_ACCESS include operations which this guest does not implement.
    const unsigned rights = ReadControl | (manager ? Connect | Enumerate | QueryLock :
                                          QueryConfig | QueryStatus | EnumerateDependents | Interrogate);
    if (access & 0x82000000u) { // GENERIC_READ or MAXIMUM_ALLOWED
        access = (access & ~0x82000000u) | rights;
    }
    if (manager) access |= Connect;
    return !(access & ~rights);
}
}
