// SPDX-License-Identifier: GPL-2.0-or-later
// Limited Unicode entry points for XP System32 programs running above the
// 9x USER implementation. The existing handlers own all guest windows.
// Text in these dialogs is limited to the installed ANSI code page.
#include <string>
namespace X86
{
bool Application::XpUnicodeApi(ApiName name, const unsigned *args, unsigned &result)
{
    constexpr char directory[] = "C:\\WINDOWS\\SYSTEM32\\";
    if (strncasecmp(modules[0].path, directory, sizeof directory - 1))
        return false;

    unsigned a[16];
    memcpy(a, args, sizeof a);
    struct Scratch {
        Application &app;
        unsigned addresses[6] = {}, used = 0;
        ~Scratch() { while (used) app.Free(addresses[--used]); }
        unsigned Make(unsigned size) {
            if (used == 6) return 0;
            const auto ptr = app.Allocate(size);
            if (ptr) addresses[used++] = ptr;
            return ptr;
        }
    } scratch{*this};
    // An integer resource ID needs no conversion. Bound each string before
    // allocating space in the guest, including for explicit DrawText counts.
    auto narrow = [&](unsigned &p, bool resource = false, unsigned length = ~0u) {
        if (!p || (resource && p <= 65535)) return true;
        if (length != ~0u && length > 32767) return false;
        std::string text;
        for (unsigned i = 0; i != length; ++i) {
            unsigned short ch = 0;
            if (i > 32767 || p > ~0u - 2 * i - 1 || !Read(p + 2 * i, &ch, 2)) return false;
            if (!ch && length == ~0u) break;
            text.push_back(char(AnsiNarrow(ch)));
        }
        const unsigned bytes = unsigned(text.size()) + 1;
        p = scratch.Make(bytes);
        return p && Store(p, text.c_str(), bytes);
    };
    auto textOut = [&](const char *api, unsigned slot, unsigned sizeSlot) {
        const unsigned dest = a[slot], size = a[sizeSlot];
        if (!dest || !size || size > 32768 || dest > ~0u - 2 * size) return false;
        a[slot] = scratch.Make(size);
        if (!a[slot]) return false;
        result = Api(api, a);
        if (result >= size) return false;
        for (unsigned i = 0; i <= result; ++i) {
            unsigned char ch = 0;
            if (i < result && !Read(a[slot] + i, &ch, 1)) return false;
            const unsigned short w = AnsiWide(ch);
            if (!Store(dest + 2 * i, &w, 2)) return false;
        }
        return true;
    };
    const char *ansi = nullptr;
    switch (name.id)
    {
    API_CASE("CharNextW") {
        unsigned short ch = 0;
        if (!a[0] || !Read(a[0], &ch, 2)) return false;
        result = a[0] + (ch ? 2 : 0);
        return true;
    }
    API_CASE("lstrcpynW") {
        if (!a[0] || !a[1] || !a[2] || a[2] > 32768) return false;
        for (unsigned i = 0; i < a[2]; ++i) {
            unsigned short ch = 0;
            if (i + 1 < a[2] && !Read(a[1] + i * 2, &ch, 2)) return false;
            if (!Store(a[0] + i * 2, &ch, 2)) return false;
            if (!ch) break;
        }
        result = a[0];
        return true;
    }
    API_CASE("lstrcmpW")
    API_CASE("lstrcmpiW")
        if (!narrow(a[0]) || !narrow(a[1])) return false;
        ansi = API_IS(name, "lstrcmpW") ? "lstrcmpA" : "lstrcmpiA";
        break;
    API_CASE("CreateEventW")
        if (!narrow(a[3])) return false;
        ansi = "CreateEventA";
        break;
    API_CASE("GetProfileStringW")
        if (!a[0] || !a[1] || !narrow(a[0]) || !narrow(a[1]) || !narrow(a[2])) return false;
        return textOut("GetProfileStringA", 3, 4);
    API_CASE("GetProfileIntW")
        if (!narrow(a[0]) || !narrow(a[1])) return false;
        ansi = "GetProfileIntA";
        break;
    API_CASE("WriteProfileStringW")
        if (!narrow(a[0]) || !narrow(a[1]) || !narrow(a[2])) return false;
        ansi = "WriteProfileStringA";
        break;
    API_CASE("LoadStringW") return textOut("LoadStringA", 2, 3);
    API_CASE("GetWindowTextW") return textOut("GetWindowTextA", 1, 2);
    API_CASE("GetDlgItemTextW") return textOut("GetDlgItemTextA", 2, 3);
    API_CASE("SetWindowTextW")
        if (!narrow(a[1])) return false;
        ansi = "SetWindowTextA";
        break;
    API_CASE("SetDlgItemTextW")
        if (!narrow(a[2])) return false;
        ansi = "SetDlgItemTextA";
        break;
    API_CASE("DrawTextW")
        if ((a[4] & 0x10000) || !narrow(a[1], false, a[2])) return false; // DT_MODIFYSTRING
        ansi = "DrawTextA";
        break;
    API_CASE("RegisterClassExW")
    API_CASE("RegisterClassW") {
        const bool extended = API_IS(name, "RegisterClassExW");
        unsigned wc[12] = {};
        const unsigned size = extended ? 48 : 40;
        const unsigned menu = extended ? 9 : 8;
        if (!Read(a[0], wc, size) || !narrow(wc[menu], true) || !narrow(wc[menu + 1], true)) return false;
        a[0] = scratch.Make(size);
        if (!a[0] || !Store(a[0], wc, size)) return false;
        ansi = extended ? "RegisterClassExA" : "RegisterClassA";
        break;
    }
    API_CASE("CreateWindowExW")
        if (!narrow(a[1], true) || !narrow(a[2])) return false;
        ansi = "CreateWindowExA";
        break;
    API_CASE("LoadIconW") ansi = "LoadIconA"; break;
    API_CASE("LoadCursorW") ansi = "LoadCursorA"; break;
    API_CASE("LoadMenuW") ansi = "LoadMenuA"; break;
    API_CASE("LoadAcceleratorsW") ansi = "LoadAcceleratorsA"; break;
    API_CASE("DialogBoxParamW") ansi = "DialogBoxParamA"; break;
    API_CASE("CreateDialogParamW") ansi = "CreateDialogParamA"; break;
    // USER already translated text before entering a subclass procedure.
    // Forwarding the message to the original control must preserve its buffer.
    API_CASE("CallWindowProcW") ansi = "CallWindowProcA"; break;
    API_CASE("DefWindowProcW") ansi = "DefWindowProcA"; break;
    API_CASE("SendMessageW")
        if (a[1] == 0xc && !narrow(a[3])) return false; // WM_SETTEXT
        if (a[1] == 0xd) return textOut("SendMessageA", 3, 2); // WM_GETTEXT
        ansi = "SendMessageA";
        break;
    API_CASE("SetWindowLongW") ansi = "SetWindowLongA"; break;
    API_CASE("GetWindowLongW") ansi = "GetWindowLongA"; break;
    API_CASE("GetMessageW") ansi = "GetMessageA"; break;
    API_CASE("PeekMessageW") ansi = "PeekMessageA"; break;
    API_CASE("DispatchMessageW") ansi = "DispatchMessageA"; break;
    API_CASE("TranslateAcceleratorW") ansi = "TranslateAcceleratorA"; break;
    API_CASE("IsDialogMessageW") ansi = "IsDialogMessageA"; break;
    API_CASE("SystemParametersInfoW")
        if (a[0] != 0x30) return false; // SPI_GETWORKAREA returns a RECT
        ansi = "SystemParametersInfoA";
        break;
    default: return false;
    }
    if ((!strncmp(ansi, "Load", 4) || API_IS(name, "DialogBoxParamW") ||
         API_IS(name, "CreateDialogParamW")) && !narrow(a[1], true)) return false;
    result = Api(ansi, a);
    return true;
}
} // namespace X86
