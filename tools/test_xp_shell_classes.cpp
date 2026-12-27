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
    assert(XpShell::Parse(u"{ecd4fc4d-521c-11d0-b792-00a0c90312e1}", id));
    assert(XpShell::Server(id) == XpShell::Browser);
    assert(XpShell::Parse(u"{a5e46e3a-8849-11d1-9d8c-00c04fc99d61}", id));
    assert(XpShell::Server(id) == XpShell::Web);
    for (const auto &entry : XpShell::Installed) {
        assert(entry.path && XpShell::Server(entry.id) == entry.path);
        XpShell::Format(entry.id, text);
        assert(XpShell::Parse(text, id) && !std::memcmp(id, entry.id, sizeof id));
        for (const auto &other : XpShell::Installed)
            assert(&entry == &other || std::memcmp(entry.id, other.id, sizeof id));
    }
}
