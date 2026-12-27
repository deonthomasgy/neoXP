// SPDX-License-Identifier: GPL-2.0-or-later
#include "xp_shell_classes.h"
#include <cassert>
#include <cstring>

int main()
{
    unsigned id[4] = {};
    assert(XpShell::Parse(u"{01234567-89AB-CDEF-1020-304050607080}", id));
    assert(id[0] == 0x01234567 && id[1] == 0xcdef89ab &&
           id[2] == 0x40302010 && id[3] == 0x80706050);
    char16_t text[39];
    XpShell::Format(id, text);
    assert(!std::memcmp(text, u"{01234567-89AB-CDEF-1020-304050607080}", sizeof text));
    unsigned char value[] = "{01234567-89AB-CDEF-1020-304050607080}";
    unsigned decoded[4] = {};
    assert(XpShell::ParseClassValue(value,38,decoded) && !std::memcmp(decoded,id,sizeof id));
    assert(XpShell::ParseClassValue(value,39,decoded) && !std::memcmp(decoded,id,sizeof id));
    assert(!XpShell::ParseClassValue(nullptr,39,decoded));
    assert(!XpShell::ParseClassValue(value,37,decoded));
    assert(!XpShell::ParseClassValue(value,40,decoded));
    value[38] = 'x';
    assert(!XpShell::ParseClassValue(value,39,decoded));
    value[20] = 0;
    assert(!XpShell::ParseClassValue(value,38,decoded));
    assert(!std::memcmp(decoded,id,sizeof id));
    assert(!XpShell::Server(id));
    for (unsigned i = 0; i < 39; ++i) {
        const auto saved = text[i];
        text[i] = 'x';
        assert(!XpShell::Parse(text, id));
        text[i] = saved;
    }
    assert(XpShell::Parse(u"{00000000-0000-0000-C000-000000000046}", id));
    assert(id[0] == 0 && id[1] == 0 && id[2] == 0xc0 && id[3] == 0x46000000);
    assert(!XpShell::Server(id));
    assert(XpShell::Parse(u"{00021401-0000-0000-c000-000000000046}", id));
    assert(XpShell::Server(id) == XpShell::Shell);
    assert(XpShell::Parse(u"{4622ad11-ff23-11d0-8d34-00a0c90f2719}", id));
    assert(XpShell::Server(id) == XpShell::Shell);
    assert(XpShell::Parse(u"{ecd4fc4d-521c-11d0-b792-00a0c90312e1}", id));
    assert(XpShell::Server(id) == XpShell::Browser);
    assert(XpShell::Parse(u"{a5e46e3a-8849-11d1-9d8c-00c04fc99d61}", id));
    assert(XpShell::Server(id) == XpShell::Web);
    assert(XpShell::Parse(u"{efa24e64-b078-11d0-89e4-00c04fc9e26e}", id));
    assert(XpShell::Server(id) == XpShell::Web);
    assert(XpShell::Parse(u"{43a8f463-4222-11d2-b641-006097df5bd4}", id));
    assert(XpShell::Server(id) == XpShell::Web);
    assert(XpShell::Parse(u"{efa24e61-b078-11d0-89e4-00c04fc9e26e}", id));
    assert(XpShell::Server(id) == XpShell::Web);
    assert(XpShell::Parse(u"{efa24e62-b078-11d0-89e4-00c04fc9e26e}", id));
    assert(XpShell::Server(id) == XpShell::Web);
    assert(XpShell::Parse(u"{8856f961-340a-11d0-a96b-00c04fd705a2}", id));
    assert(XpShell::Server(id) == XpShell::Web);
    assert(XpShell::Parse(u"{6D5313C0-8C62-11D1-B2CD-006097DF8C11}", id));
    assert(XpShell::Server(id) == XpShell::Shell);
    assert(XpShell::Parse(u"{EF8AD2D1-AE36-11D1-B2D2-006097DF8C11}", id));
    assert(XpShell::Server(id) == XpShell::Browser);
    assert(XpShell::Parse(u"{AF4F6510-F982-11D0-8595-00AA004CD6D8}", id));
    assert(XpShell::Server(id) == XpShell::Browser);
    for (const auto &entry : XpShell::Installed) {
        assert(entry.path && XpShell::Server(entry.id) == entry.path);
        XpShell::Format(entry.id, text);
        assert(XpShell::Parse(text, id) && !std::memcmp(id, entry.id, sizeof id));
        for (const auto &other : XpShell::Installed)
            assert(&entry == &other || std::memcmp(entry.id, other.id, sizeof id));
    }

    unsigned pidl[] = {0x501f0014,0x20d04fe0,0x10693aea,0x0008d8a2,0x9d30302b,0x12340000};
    auto read = [&](unsigned p, void *out, unsigned size) {
        if (p < 100 || size > 22 || p - 100 > 22 - size) return false;
        std::memcpy(out,reinterpret_cast<unsigned char *>(pidl) + (p - 100),size);
        return true;
    };
    assert(XpShell::DesktopFolder(100,read) == 17);
    assert(!XpShell::DesktopFolder(0,read) && !XpShell::DesktopFolder(~0u - 5,read));
    pidl[0] = 0x801f0014;
    assert(XpShell::DesktopFolder(100,read) == 17);
    assert(XpShell::Parse(u"{450d8fba-ad25-11d0-98a8-0800361b1103}", id));
    std::memcpy(pidl+1,id,sizeof id);
    assert(XpShell::DesktopFolder(100,read) == 5);
    for (unsigned i = 0; i < 6; ++i) {
        pidl[i] ^= 1;
        assert(!XpShell::DesktopFolder(100,read));
        pidl[i] ^= 1;
    }
    assert(XpShell::Parse(u"{645ff040-5081-101b-9f08-00aa002f954e}", id));
    std::memcpy(pidl+1,id,sizeof id);
    assert(XpShell::DesktopFolder(100,read) == 10);
    assert(XpShell::Parse(u"{208d2c60-3aea-1069-a2d7-08002b30309d}", id));
    std::memcpy(pidl+1,id,sizeof id);
    assert(XpShell::DesktopFolder(100,read) == 18);
    pidl[5] |= 1; // A child of a root item is not the desktop icon.
    assert(!XpShell::DesktopFolder(100,read));
    assert(!XpShell::DesktopFile(100,read));
    pidl[0] = 0x00310014;
    assert(!XpShell::DesktopFile(100,read));
    pidl[5] = 0;
    assert(XpShell::DesktopFile(100,read));
    pidl[0] = 0x00320014;
    assert(XpShell::DesktopFile(100,read));
    pidl[0] = 0x00310008;
    assert(!XpShell::DesktopFile(100,read));
    pidl[0] = 0x0032ffff;
    assert(!XpShell::DesktopFile(100,read));
}
