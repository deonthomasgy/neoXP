// SPDX-License-Identifier: GPL-2.0-or-later
// Run the XP adapter against synthetic guest memory, without Windows files.
#include "api_name.h"
#include <cassert>
#include <cstring>
#include <strings.h>

namespace X86
{
struct Application {
    struct Module { const char *path; } modules[1] = {{R"(C:\WINDOWS\system32\calc.exe)"}};
    unsigned char memory[4096] = {};
    unsigned temporary = 0;
    bool Read(unsigned p, void *data, unsigned size) {
        if (p >= sizeof memory || size > sizeof memory - p) return false;
        memcpy(data, memory + p, size);
        return true;
    }
    bool Store(unsigned p, const void *data, unsigned size) {
        if (p >= sizeof memory || size > sizeof memory - p) return false;
        memcpy(memory + p, data, size);
        return true;
    }
    unsigned Allocate(unsigned n) {
        assert(!temporary && n <= 2048);
        return temporary = 2048;
    }
    void Free(unsigned p) { assert(temporary == p); temporary = 0; }
    unsigned AnsiNarrow(unsigned c) { return c <= 255 ? c : '?'; }
    unsigned AnsiWide(unsigned c) { return c; }
    unsigned Api(const char *name, const unsigned *a) {
        if (!strcmp(name, "GetWindowTextA")) {
            assert(a[2] == 3 && Store(a[1], "42", 3));
            return 2;
        }
        assert(!strcmp(name, "SetWindowTextA"));
        assert(!strcmp(reinterpret_cast<char *>(memory + a[1]), "42"));
        return 1;
    }
    bool XpUnicodeApi(ApiName, const unsigned *, unsigned &);
};
}
#include "x86_xp_unicode.inc"

int main()
{
    X86::Application app;
    unsigned args[16] = {1, 200, 3}, result = 0;
    assert(app.XpUnicodeApi("GetWindowTextW", args, result) && result == 2);
    assert(!app.temporary && !memcmp(app.memory + 200, u"42", 6));
    assert(app.XpUnicodeApi("SetWindowTextW", args, result) && result == 1);
    assert(!app.temporary);
    args[0] = 200;
    assert(app.XpUnicodeApi("CharNextW", args, result) && result == 202);
    args[0] = 204;
    assert(app.XpUnicodeApi("CharNextW", args, result) && result == 204);
    args[0] = 300;
    args[2] = 2;
    assert(app.XpUnicodeApi("lstrcpynW", args, result) && result == 300);
    assert(!memcmp(app.memory + 300, u"4", 4));
    args[1] = 4095;
    assert(!app.XpUnicodeApi("SetWindowTextW", args, result));
    args[1] = 200;
    app.modules[0].path = R"(C:\WINDOWS\neoXPShell.exe)";
    assert(!app.XpUnicodeApi("SetWindowTextW", args, result));
}
