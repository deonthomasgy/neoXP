// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace XpNt {
// Target ABI of the 32-bit XP profile. The host reads the build and
// service pack from the installed SOFTWARE hive before starting USER.
struct Version {
    unsigned major = 5, minor = 1, build = 2600;
    unsigned short sp_major = 0, sp_minor = 0, suite = 0;
    unsigned char product_type = 1; // VER_NT_WORKSTATION
    char service_pack[128] = {};
    unsigned Packed() const { return (build << 16) | (minor << 8) | major; }
    // The caller supplies a zeroed buffer and the requested structure size.
    // OSVERSIONINFOA ends before the two extra words in OSVERSIONINFOEXA.
    bool Ansi(unsigned (&out)[39]) const {
        if (out[0] != 148 && out[0] != 156) return false;
        out[1] = major;
        out[2] = minor;
        out[3] = build;
        out[4] = 2; // VER_PLATFORM_WIN32_NT
        auto *text = reinterpret_cast<unsigned char *>(out+5);
        for (unsigned i=0; i<127 && service_pack[i]; ++i) text[i] = service_pack[i];
        if (out[0] == 156) {
            out[37] = sp_major | (unsigned(sp_minor) << 16);
            out[38] = suite | (unsigned(product_type) << 16);
        }
        return true;
    }
};
inline Version version;
}
