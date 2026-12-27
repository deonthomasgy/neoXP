// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "xp_nt_version.h"

namespace XpNt {
// Per-machine configuration from the selected XP control set. The catalog
// is replaced on profile load, never persisted into a saved guest process.
struct Service {
    char name[257], display[257], path[521], group[257], account[257], dependencies[1024];
    unsigned type, start, error, tag;
    char description[1025];
};
inline Service services[1024] = {};
inline unsigned service_count = 0;
inline char computer_name[256] = {};

// A small, read-only view of the imported machine. Restrict the bridge to
// the keys consumers use. In particular do not copy the entire SOFTWARE
// hive, opaque installer records, keys or unrelated user data.
struct Profile {
    Version version;
    bool display = false;
    char classic[712] = {}; // XP version 2 appearance scheme from Default User
    char startup[260] = {}, shutdown[260] = {}; // resolved XP session sound aliases
    char default_startup[260] = {}, default_shutdown[260] = {};
    struct Entry {
        char path[96]; // also owns the selected Hardware Profiles\#### path
        const char *name;
        char text[260];
        unsigned type = 1;
    };
    // These values from the XP SOFTWARE hive are only installed on a
    // standalone drive. Keep the compatibility shell's own registrations.
    struct ShellEntry {
        char path[160];
        const char *name; // null for an empty key, "" for a default value
        char text[260];
        unsigned type;
    };
    // Allow space for Explorer's installed Folder Options descriptors.
    ShellEntry shell[320] = {};
    unsigned shell_count = 0;
    // Display fields only. Never carry an installer command, URL, icon
    // path or registration data into the standalone program list.
    struct Program {
        char key[160], name[260], publisher[128], version[64];
        unsigned size_kb;
    };
    Program programs[256] = {};
    unsigned program_count = 0;
    Entry values[32] = {};
    unsigned count = 0;
    static constexpr char current[] = "Software\\Microsoft\\Windows NT\\CurrentVersion";
    static constexpr char winlogon[] = "Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon";
    static constexpr char boot[] = "Software\\Microsoft\\Windows NT\\CurrentVersion\\IniFileMapping\\system.ini\\boot";
    static constexpr char shell_mapping[] = "SYS:Microsoft\\Windows NT\\CurrentVersion\\Winlogon";
    static constexpr char computer[] = "System\\CurrentControlSet\\Control\\ComputerName\\ComputerName";
    static constexpr char options[] = "System\\CurrentControlSet\\Control\\ProductOptions";
    static constexpr char config[] = "System\\CurrentControlSet\\Control\\IDConfigDB";
};
}
