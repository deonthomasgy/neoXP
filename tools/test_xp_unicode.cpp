// SPDX-License-Identifier: GPL-2.0-or-later
// Run the XP adapter against synthetic guest memory, without Windows files.
#include "api_name.h"
#include <cassert>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace User {
bool IsEdit(unsigned hwnd) { return hwnd == 0x401; }
unsigned CommonControl(unsigned hwnd) {
    if (hwnd == 0x404 || hwnd == 0x405) return 6;
    return hwnd == 0x402 || hwnd == 0x403 ? 4 : 0;
}
unsigned Style(unsigned hwnd) { return hwnd == 0x403 || hwnd == 0x405 ? 0x10 : 0; }
}

namespace X86
{
struct Application {
    struct Module { const char *path; } modules[1] = {{R"(C:\WINDOWS\system32\calc.exe)"}};
    static constexpr unsigned bytes = 98304;
    unsigned char memory[bytes] = {};
    struct Memory {
        bool Access(unsigned p, unsigned n, bool) const { return p && p < bytes && n <= bytes - p; }
    } virtual_memory;
    unsigned ShellIconApi(ApiName name, const unsigned *a) {
        assert(API_IS(name,"ExtractIconExA") && !strcmp(ReadString(a[0]),"icons.dll"));
        assert(a[1] == 0 && a[2] && !a[3] && a[4] == 1);
        const unsigned icon = 42;
        return Store(a[2], &icon, sizeof icon);
    }
    bool used[10] = {};
    unsigned temporary = 0, last_error = 0;
    unsigned local_bytes = 0, locks = 0;
    bool cancel = false, read_only = false;
    struct {
        struct {
            bool Drive(char letter) const { return letter=='C' || letter=='E'; }
            unsigned DriveType(char letter) const { return letter=='E' ? 5u : 3u; }
        } store;
    } files;
    unsigned Device(ApiName name, const unsigned *a) {
        switch (name.id) {
#include "x86_xp_devices.inc"
        default: assert(false);
        }
    }
    unsigned changes = 0;
    struct EditHandle { unsigned hwnd, memory; bool blocked = false; } edit_handles[2] = {};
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
        assert(n <= 8192);
        for (unsigned i=0; i<10; ++i) if (!used[i]) {
            used[i] = true;
            ++temporary;
            return 8192 + 8192*i;
        }
        assert(false);
        return 0;
    }
    void Free(unsigned p) {
        assert(temporary && !(p%8192) && p >= 8192 && p <= 81920 && used[p/8192-1]);
        used[p/8192-1] = false;
        --temporary;
    }
    const char *ReadString(unsigned p) {
        assert(p < sizeof memory && memchr(memory+p, 0, sizeof memory-p));
        return reinterpret_cast<const char *>(memory+p);
    }
    unsigned FormatMessage(const unsigned *a) {
        assert(a[0] == 0x400 && a[5] == 8192 && a[6] == 5812);
        assert(!strcmp(ReadString(a[1]), "%1!ls! %2!ls! %% %3!d!"));
        assert(Store(a[4], "Luna Blue % 3", 14));
        return 13;
    }
    unsigned AnsiNarrow(unsigned c) { return c <= 255 ? c : '?'; }
    unsigned AnsiWide(unsigned c) { return c; }
    unsigned ThreadId() { return 7; }
    struct { struct { unsigned peek = 0; } xp_pump; } threads[2];
    unsigned current_thread = 0;
    unsigned Read32(unsigned p) {
        unsigned value;
        assert(Read(p,&value,4));
        return value;
    }
    static constexpr unsigned ModuleCapacity = 8;
    bool system_panel = false, programs_panel = false;
    unsigned FindModule(const char *dll) {
        if (!strcasecmp(dll, "C:\\WINDOWS\\system32\\appwiz.cpl")) return programs_panel ? 3 : ModuleCapacity;
        if (!strcasecmp(dll, "C:\\WINDOWS\\system32\\sysdm.cpl")) return system_panel ? 2 : ModuleCapacity;
        assert(!strcmp(dll, "COMDLG32.DLL")); return 1;
    }
    unsigned ModuleProcedure(unsigned id, const char *name, unsigned ordinal) {
        assert(id == 1 && !ordinal);
        if (!strcmp(name, "GetOpenFileNameA")) return 2;
        assert(!strcmp(name, "GetSaveFileNameA"));
        return 3;
    }
    unsigned Call(unsigned proc, const unsigned *args, unsigned count) {
        if (proc == 0xabc) {
            assert(count == 6 && args[0] == 3000 && args[1] == 0x401 && args[2] == 1 && args[3] == 3);
            assert(args[4] == (args[5] ? 1u : 2u));
            return 8 + args[5];
        }
        unsigned frame[19];
        assert(count == 1 && Read(args[0], frame, sizeof frame) && frame[0] == sizeof frame);
        assert(!memcmp(memory + frame[3], "Text\0*.txt\0", 12));
        assert(frame[8] == 260 && !memcmp(memory + frame[7], "note.txt", 9));
        assert(frame[13] == 2 && !frame[17] && !frame[18]);
        assert(Store(frame[7], "C:\\done.txt", 12) && Store(frame[9], "done.txt", 9));
        if (cancel) { assert(proc == 2); return 0; }
        assert(proc == 3);
        frame[6] = 1;
        frame[13] |= 1;
        frame[14] = 3 | (8 << 16);
        return Store(args[0], frame, sizeof frame);
    }
    unsigned XpExplorerApi(ApiName name, const unsigned *a) {
        if (API_IS(name,"XPDesktopChanged")) {
            assert(!strcmp(ReadString(a[0]),"One"));
            if (a[1]) assert(!strcmp(ReadString(a[1]),"Two"));
            ++changes;
            return 1;
        }
        assert(API_IS(name,"XPLinkDirectory") && a[0] == 3000);
        assert(!strcmp(ReadString(a[1]),"program.lnk"));
        return Store(a[3],"C:\\Fixture",11);
    }
    unsigned FileApi(ApiName name, const unsigned *a) {
        assert(API_IS(name,"FindFirstFileExA") && !strcmp(ReadString(a[0]),"C:\\Favorites\\*"));
        assert(!a[1] && a[2] && a[3] == 1 && !a[4] && !a[5]);
        const unsigned directory = 16;
        assert(Store(a[2],&directory,4) && Store(a[2]+44,"Test Folder",12));
        assert(Store(a[2]+304,"TESTFO~1",9));
        return 0x30000101;
    }
    unsigned Api(const char *name, const unsigned *a) {
        if (!strcmp(name,"SystemParametersInfoA")) {
            assert(a[0] == 0x2d && a[1] == 76 && Read32(a[2]) == 76);
            const int metrics[] = {76,75,80,1,-11,0,0,0,400};
            return Store(a[2],metrics,sizeof metrics) && Store(a[2]+44,"Tahoma",7);
        }
        if (!strcmp(name,"PeekMessageA")) return 2;
        if (!strcmp(name,"AddAtomA") || !strcmp(name,"FindAtomA")) {
            if (a[0] == 42) return 42;
            assert(!strcmp(ReadString(a[0]),"DirectUI"));
            return 0xc001;
        }
        if (!strcmp(name,"GetAtomNameA")) {
            assert(a[0] == 0xc001 && a[2] == 9 && Store(a[1],"DirectUI",9));
            return 8;
        }
        if (!strcmp(name,"FindFirstChangeNotificationA")) {
            assert(!strcmp(ReadString(a[0]),"One") && a[1] == 1 && a[2] == 0x17);
            if (read_only) { last_error = 3; return ~0u; }
            return 0x60002008;
        }
        if (!strcmp(name,"GetDiskFreeSpaceA") || !strcmp(name,"GetDiskFreeSpaceExA")) {
            assert(!strcmp(ReadString(a[0]),"C:\\"));
            const unsigned n = !strcmp(name,"GetDiskFreeSpaceA") ? 512 : 8192;
            return Store(a[1],&n,sizeof n);
        }
        if (!strcmp(name,"GetVolumeInformationA")) {
            assert(!strcmp(ReadString(a[0]),"C:\\"));
            return a[2] >= 6 && a[7] >= 6 && Store(a[1],"Label",6) && Store(a[6],"neoXP",6);
        }
        if (!strcmp(name,"GetFullPathNameA")) {
            assert(!strcmp(ReadString(a[0]),"One") && a[1] >= 7);
            const unsigned leaf = a[2]+3;
            assert(Store(a[2],"C:\\One",7) && (!a[3] || Store(a[3],&leaf,4)));
            return 6;
        }
        if (!strcmp(name,"GetLongPathNameA") || !strcmp(name,"GetShortPathNameA")) {
            assert(!strcmp(ReadString(a[0]),"One") && a[2] >= 4);
            assert(Store(a[1],!strcmp(name,"GetLongPathNameA") ? "One" : "ONE",4));
            return 3;
        }
        if (!strcmp(name,"DeleteFileA") || !strcmp(name,"CreateDirectoryA") || !strcmp(name,"MoveFileA") ||
            !strcmp(name,"RemoveDirectoryA")) {
            assert(!strcmp(ReadString(a[0]),"One"));
            if (!strcmp(name,"MoveFileA")) assert(!strcmp(ReadString(a[1]),"Two"));
            return !read_only;
        }
        if (!strcmp(name,"CreateFileA")) {
            assert(!strcmp(ReadString(a[0]),"program.lnk"));
            return 0x100 + a[2];
        }
        if (!strcmp(name,"SetWindowsHookExA")) {
            assert(a[0] == 3 && a[1] == 45 && a[2] == 12 && a[3] == ThreadId());
            return 123;
        }
        if (!strcmp(name, "GetCurrentDirectoryA")) {
            if (a[0] < 4) return 4;
            assert(Store(a[1], "C:\\", 4));
            return 3;
        }
        if (!strcmp(name, "CreateSemaphoreA")) {
            assert(a[1] == 0 && a[2] == 65535 && !a[3]);
            return 0x800;
        }
        if (!strcmp(name, "GetPrivateProfileIntA")) {
            assert(!strcmp(ReadString(a[0]), "Shell"));
            assert(!strcmp(ReadString(a[1]), "Color"));
            assert(!strcmp(ReadString(a[3]), "desktop.ini"));
            return a[2];
        }
        if (!strcmp(name, "CreateProcessA")) {
            if (!strcmp(ReadString(a[0]),"C:\\WINDOWS\\system32\\rundll32.exe"))
                assert(!strcmp(ReadString(a[1]),"rundll32 shell32.dll,Control_RunDLL sysdm.cpl"));
            else if (!strcmp(ReadString(a[0]),"C:\\WINDOWS\\system32\\control.exe"))
                assert(!strcmp(ReadString(a[1]),"control sysdm.cpl"));
            else if (!strcmp(ReadString(a[0]),"C:\\WINDOWS\\system32\\verclsid.exe"))
                assert(!strcmp(ReadString(a[1]),"verclsid.exe"));
            else {
                assert(!strcmp(ReadString(a[0]), "C:\\WINDOWS\\explorer.exe"));
                assert(!strcmp(ReadString(a[1]), "explorer.exe /idlist,:12:1,"));
            }
            assert(a[5] == 0x4000010 && !a[6]);
            unsigned startup[17] = {};
            assert(Read(a[8], startup, sizeof startup) && startup[0] == 68);
            const bool link = startup[11] & 0x800;
            assert(!strcmp(ReadString(a[7]),link ? "C:\\Fixture" : "C:\\"));
            assert(!startup[1] && !startup[2] && !strcmp(ReadString(startup[3]),link ? "program.lnk" : "Explorer"));
            return 1;
        }
        if (!strcmp(name, "GetMenuStringA")) {
            assert(a[0] == 1 && a[1] == 0 && a[4] == 0x400);
            if (!a[3]) return 5;
            const unsigned n = a[3] > 5 ? 5 : a[3]-1;
            assert(Store(a[2], "&Open", n) && Store(a[2]+n, "", 1));
            return n;
        }
        if (!strcmp(name, "InsertMenuA")) {
            assert(a[0] == 1 && a[1] == 0 && a[2] == 0x400 && a[3] == 7);
            assert(!strcmp(ReadString(a[4]), "&Open"));
            return 1;
        }
        if (!strcmp(name, "GlobalMemoryStatus")) {
            const unsigned data[] = {32, 25, 8192, 6144, 16384, 12288, 0x7fff0000u, 65536};
            assert(Store(a[0], data, sizeof data)); return 0;
        }
        if (!strcmp(name, "FormatMessageA")) {
            assert((a[0] == 0x1200 || a[0] == 0x1000) && a[5] == 8 && Store(a[4], "Failure", 8));
            return 7;
        }
        if (!strcmp(name, "CharUpperA")) return std::toupper(a[0]);
        if (!strcmp(name, "CharLowerA")) return std::tolower(a[0]);
        if (!strcmp(name, "GetObjectType")) return 6;
        if (!strcmp(name, "GetObjectA")) {
            assert(a[1] == 60);
            const unsigned height = 15;
            assert(Store(a[2], &height, 4) && Store(a[2] + 28, "Courier", 8));
            return 60;
        }
        if (!strcmp(name, "CreateFontIndirectA")) {
            assert(memory[a[0]] == 15 && !memcmp(memory + a[0] + 28, "Courier", 8));
            return 0x432;
        }
        if (!strcmp(name, "GetTimeFormatA")) {
            if (a[5]) assert(a[5] == 6 && Store(a[4], "12:34", 6));
            return 6;
        }
        if (!strcmp(name, "LocalAlloc")) {
            assert(a[0] == 2 && a[1] <= 2048);
            local_bytes = a[1];
            return 0x200;
        }
        if (!strcmp(name, "LocalLock")) { assert(a[0] == 0x200); ++locks; return 4096; }
        if (!strcmp(name, "LocalUnlock")) { assert(a[0] == 0x200 && locks); return --locks; }
        if (!strcmp(name, "LocalSize")) { assert(a[0] == 0x200); return local_bytes; }
        if (!strcmp(name, "SendMessageA")) {
            if (a[0] == 0x402) {
                assert(a[1] == 0x181 && !memcmp(memory + a[3], "Profile 1", 10));
                return 0;
            }
            if (a[0] == 0x403) { assert(a[1] == 0x180 && a[3] == 0xabcdef12); return 1; }
            if (a[0] == 0x404) { assert(a[1] == 0x143 && !strcmp(ReadString(a[3]), "Luna")); return 2; }
            if (a[0] == 0x405) { assert(a[1] == 0x143 && a[3] == 0x12345678); return 3; }
            assert(a[0] == 0x401);
            if (a[1] == 0xcf) { read_only = a[2] != 0; return 1; }
            if (a[1] == 0x0e) return 6;
            if (a[1] == 0x0d) {
                assert(a[2] == 7 && Store(a[3], "a\r\ncaf", 7));
                return 6;
            }
            assert(a[1] == 0x0c && (!memcmp(memory + a[3], "a\r\ncaf", 7) ||
                                     (read_only && !memcmp(memory + a[3], "neoXP", 5))));
            return 1;
        }
        if (!strcmp(name, "RegSetValueExA")) {
            assert(a[3] == 7 && a[5] == 5 && !memcmp(memory + a[4], "A\0B\0", 5));
            return 0;
        }
        if (!strcmp(name,"RegQueryValueA")) {
            assert(!strcmp(ReadString(a[1]),"New"));
            unsigned bytes = 0;
            assert(Read(a[3],&bytes,4));
            if (a[2]) assert(bytes == 4 && Store(a[2],"XP!",4));
            bytes = 4;
            assert(Store(a[3],&bytes,4));
            return 0;
        }
        if (!strcmp(name, "RegQueryValueExA")) {
            const unsigned type = a[0], bytes = type == 7 ? 5 : 4;
            assert(Store(a[3], &type, 4) && Store(a[5], &bytes, 4));
            if (a[4]) assert(Store(a[4], "A\0B\0", bytes));
            return 0;
        }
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
    {
        const char16_t path[] = u"C:\\Favorites\\*";
        unsigned search[16] = {4000,0,5000,1};
        assert(app.Store(4000,path,sizeof path));
        assert(app.XpUnicodeApi("FindFirstFileExW",search,result) && result == 0x30000101);
        unsigned attributes = 0;
        assert(!app.temporary && app.Read(5000,&attributes,4) && attributes == 16);
        assert(!memcmp(app.memory+5044,u"Test Folder",24));
        assert(!memcmp(app.memory+5564,u"TESTFO~1",18));
        search[2] = sizeof app.memory - 591;
        assert(app.XpUnicodeApi("FindFirstFileExW",search,result) && result == ~0u);
        assert(!app.temporary && app.last_error == 87);
    }
    args[0] = 200;
    assert(app.XpUnicodeApi("CharNextW", args, result) && result == 202);
    args[0] = 204;
    assert(app.XpUnicodeApi("CharNextW", args, result) && result == 204);
    args[0] = 300;
    args[2] = 2;
    assert(app.XpUnicodeApi("lstrcpynW", args, result) && result == 300);
    assert(!memcmp(app.memory + 300, u"4", 4));
    args[1] = sizeof app.memory - 1;
    assert(!app.XpUnicodeApi("SetWindowTextW", args, result));
    args[1] = 200;
    app.modules[0].path = R"(C:\WINDOWS\RUNDLL32.EXE)";
    unsigned version[16] = {5000}, data[72] = {284};
    assert(!app.XpUnicodeApi("GetVersionExW", version, result));
    app.system_panel = true;
    XpNt::version.sp_major = 3;
    strcpy(XpNt::version.service_pack,"Service Pack 3");
    unsigned ansi[39] = {156};
    assert(XpNt::version.Packed() == 0x0a280105u && XpNt::version.Ansi(ansi));
    assert(ansi[1]==5 && ansi[2]==1 && ansi[3]==2600 && ansi[4]==2);
    assert(!strcmp(reinterpret_cast<char *>(ansi+5),"Service Pack 3") && ansi[37]==3 && ansi[38]==65536);
    ansi[0] = 148; ansi[37] = 0xdeadbeef;
    assert(XpNt::version.Ansi(ansi) && ansi[37]==0xdeadbeef);
    ansi[0] = 147;
    assert(!XpNt::version.Ansi(ansi));
    data[71] = 0xabcdu;
    assert(app.Store(5000,data,sizeof data) && app.XpUnicodeApi("GetVersionExW",version,result) && result);
    assert(app.Read(5000,data,sizeof data) && data[1]==5 && data[2]==1 && data[3]==2600 && data[4]==2);
    assert(data[69]==3 && data[70]==65536 && data[71]==0xabcdu);
    {
        unsigned verify[16] = {5000,0x33,3|(3<<3)|(3<<12)|(3<<15)};
        const auto check = [&](unsigned ok, unsigned error=0) {
            assert(app.Store(5000,data,284) && app.XpUnicodeApi("VerifyVersionInfoW",verify,result));
            assert(result==ok && (ok || app.last_error==error));
        };
        check(1);
        data[69] = 4; check(0,1150);
        data[2] = 0; check(1); // 5.1 SP3 is newer than 5.0 SP4.
        data[2] = 1; data[69] = 3;
        verify[1] = 0x84; verify[2] = (1<<6)|(1<<21);
        check(1);
        data[3] = 2601; check(0,1150);
        verify[1] = 0x40; verify[2] = 6<<18;
        check(1);
        data[70] |= 0x200; check(0,1150);
        verify[2] = 1<<18; check(0,87);
        verify[1] = 0; check(0,87);
    }
    assert(!memcmp(data+5,u"Service Pack 3",30));
    data[0] = 276; data[69] = ~0u;
    assert(app.Store(5000,data,sizeof data) && app.XpUnicodeApi("GetVersionExW",version,result) && result);
    assert(app.Read(5000,data,sizeof data) && data[69]==~0u);
    data[0] = 64;
    assert(app.Store(5000,data,4) && app.XpUnicodeApi("GetVersionExW",version,result) && !result && app.last_error==87);
    assert(app.XpUnicodeApi("GlobalMemoryStatusEx",version,result) && result);
    assert(app.Read(5000,data,64) && data[1]==25 && data[2]==8192 && !data[3] && data[12]==65536 && !data[15]);
    unsigned profile[16] = {0x402, 0x181, 0, 5200};
    assert(app.Store(5200, u"Profile 1", 20));
    assert(app.XpUnicodeApi("SendMessageW", profile, result) && !result && !app.temporary);
    profile[0] = 0x403; profile[1] = 0x180; profile[3] = 0xabcdef12;
    assert(app.XpUnicodeApi("SendMessageW", profile, result) && result == 1 && !app.temporary);
    unsigned combo[16] = {0x404, 0x143, 0, 5200};
    assert(app.Store(5200, u"Luna", 10));
    assert(app.XpUnicodeApi("SendMessageW", combo, result) && result == 2 && !app.temporary);
    combo[0] = 0x405;
    combo[3] = 0x12345678;
    assert(app.XpUnicodeApi("SendMessageW", combo, result) && result == 3 && !app.temporary);
    constexpr char16_t format[] = u"%1 %2!s! %% %3!d!";
    unsigned insert[16] = {0x500, 5500, 0, 0, 5800, 36, 5812};
    unsigned allocated = 0;
    assert(app.Store(5500, format, sizeof format));
    assert(app.XpUnicodeApi("FormatMessageW", insert, result) && result == 13);
    assert(app.temporary == 1 && app.Read(5800, &allocated, 4));
    assert(!memcmp(app.memory + allocated, u"Luna Blue % 3", 28));
    app.Free(allocated);
    assert(!app.temporary);
    unsigned failure[16] = {0x1200, 0, 2, 0, 5200, 8};
    assert(app.XpUnicodeApi("FormatMessageW", failure, result) && result == 7);
    assert(!memcmp(app.memory + 5200, u"Failure", 16));
    failure[0] = 0x1000; // sc.exe requests plain system messages
    assert(app.XpUnicodeApi("FormatMessageW", failure, result) && result == 7);
    failure[0] |= 0x100; // do not treat a pointer-to-pointer as an output buffer
    assert(!app.XpUnicodeApi("FormatMessageW", failure, result) && !app.temporary);
    app.modules[0].path = R"(C:\WINDOWS\neoXPShell.exe)";
    assert(!app.XpUnicodeApi("SetWindowTextW", args, result));

    app.modules[0].path = R"(C:\WINDOWS\notepad.exe)";
    assert(XpCompat::DialogArguments("GetFileTitleW") == 3 && !XpCompat::DialogArguments("GetFileTitleA"));
    // XP Notepad uppercases individual command-line switches and filenames.
    unsigned command[16] = {'a'};
    assert(app.XpUnicodeApi("CharUpperW", command, result) && result == 'A');
    command[0] = 65536;
    assert(app.Store(command[0], u"Ab\u03b1", 8));
    assert(app.XpUnicodeApi("CharLowerW", command, result) && result == command[0]);
    assert(!memcmp(app.memory + command[0], u"ab\u03b1", 8));
    // Unsupported filenames must never fall through to a '?' replacement.
    assert(app.XpUnicodeApi("CreateFileW", command, result) && result == ~0u && app.last_error == 1113);
    assert(app.XpUnicodeApi("DeleteFileW", command, result) && result == 0 && app.last_error == 1113);

    unsigned font[16] = {0x432, 92, 0};
    assert(app.XpUnicodeApi("GetObjectW", font, result) && result == 92);
    font[2] = 400;
    assert(app.XpUnicodeApi("GetObjectW", font, result) && result == 92);
    assert(!memcmp(app.memory + 428, u"Courier", 16));
    font[0] = 400;
    assert(app.XpUnicodeApi("CreateFontIndirectW", font, result) && result == 0x432);
    unsigned time[16] = {};
    assert(app.XpUnicodeApi("GetTimeFormatW", time, result) && result == 6);
    time[4] = 500;
    time[5] = 6;
    assert(app.XpUnicodeApi("GetTimeFormatW", time, result) && result == 6);
    assert(!memcmp(app.memory + 500, u"12:34", 12));

    unsigned msg[16] = {0x401, 0xbd};
    assert(app.XpUnicodeApi("SendMessageW", msg, result) && result == 0x200);
    assert(!app.locks && app.local_bytes == 14 && !memcmp(app.memory + 4096, u"a\r\ncaf", 14));
    assert(app.XpUnicodeApi("SendMessageW", msg, result) && result == 0x200);
    msg[1] = 0xbc;
    msg[2] = result;
    assert(app.XpUnicodeApi("SendMessageW", msg, result) && result && !app.locks);
    // A document that cannot be represented must survive a mistaken Save.
    assert(app.Store(4096, u"\u4e16\u754c", 6));
    assert(app.XpUnicodeApi("SendMessageW", msg, result) && !result && !app.locks && app.read_only);
    unsigned save[16] = {200, 0xc0000000, 0, 0, 4};
    assert(app.XpUnicodeApi("CreateFileW", save, result) && result == ~0u && app.last_error == 5);
    assert(!memcmp(app.memory + 4096, u"\u4e16\u754c", 6));
    assert(app.Store(4096, u"a\r\ncaf", 14));
    assert(app.XpUnicodeApi("SendMessageW", msg, result) && result && !app.read_only);

    unsigned set[16] = {7, 0, 0, 7, 600, 10};
    assert(app.Store(600, u"A\0B\0", 10));
    assert(app.XpUnicodeApi("RegSetValueExW", set, result) && !result);
    set[5] = 9;
    assert(app.XpUnicodeApi("RegSetValueExW", set, result) && result == 87);
    unsigned query[16] = {7, 0, 0, 620, 640, 660}, bytes = 5;
    assert(app.Store(660, &bytes, 4));
    assert(app.XpUnicodeApi("RegQueryValueExW", query, result) && result == 234);
    assert(app.Read(660, &bytes, 4) && bytes == 10 && app.memory[620] == 7 && !app.memory[640]);
    assert(app.XpUnicodeApi("RegQueryValueExW", query, result) && !result);
    assert(!memcmp(app.memory + 640, u"A\0B\0", 10));
    query[0] = 4; // REG_DWORD is already binary.
    assert(app.XpUnicodeApi("RegQueryValueExW", query, result) && !result);
    assert(app.Read(660, &bytes, 4) && bytes == 4 && !memcmp(app.memory + 640, "A\0B\0", 4));

    unsigned legacy[16] = {1, 680, 0, 660};
    assert(app.Store(680,u"New",8));
    assert(app.XpUnicodeApi("RegQueryValueW",legacy,result) && !result);
    assert(app.Read(660,&bytes,4) && bytes == 8);
    legacy[2] = 672;
    bytes = 7;
    assert(app.Store(660,&bytes,4));
    assert(app.XpUnicodeApi("RegQueryValueW",legacy,result) && result == 234);
    assert(app.Read(660,&bytes,4) && bytes == 8 && !app.memory[672]);
    assert(app.XpUnicodeApi("RegQueryValueW",legacy,result) && !result);
    assert(!memcmp(app.memory+672,u"XP!",8) && !app.temporary);

    unsigned dialog[16] = {700}, ofn[22] = {88};
    ofn[3] = 800;
    ofn[7] = 900;
    ofn[8] = 260;
    ofn[9] = 1500;
    ofn[10] = 32;
    ofn[13] = 0x62;
    ofn[17] = 42;
    ofn[18] = 43;
    assert(app.Store(700, ofn, sizeof ofn) && app.Store(800, u"Text\0*.txt\0", 24));
    assert(app.Store(900, u"note.txt", 18));
    app.cancel = true;
    assert(app.XpUnicodeApi("GetOpenFileNameW", dialog, result) && !result);
    assert(!memcmp(app.memory + 900, u"note.txt", 18) && !app.temporary);
    app.cancel = false;
    assert(app.XpUnicodeApi("GetSaveFileNameW", dialog, result) && result);
    assert(app.Read(700, ofn, sizeof ofn) && ofn[0] == 88 && ofn[6] == 1 && ofn[13] == 0x63);
    assert(ofn[14] == (3 | (8 << 16)) && ofn[17] == 42 && ofn[18] == 43);
    assert(!memcmp(app.memory + 900, u"C:\\done.txt", 24));
    assert(!memcmp(app.memory + 1500, u"done.txt", 18) && !app.temporary);
    ofn[13] |= 0x200; // unsupported multi-selection
    assert(app.Store(700, ofn, sizeof ofn) && !app.XpUnicodeApi("GetOpenFileNameW", dialog, result));
    assert(!app.temporary);
    app.modules[0].path = "C:\\WINDOWS\\explorer.exe";
    constexpr char16_t exe[] = u"C:\\WINDOWS\\explorer.exe";
    constexpr char16_t folderCommand[] = u"explorer.exe /idlist,:12:1,";
    unsigned startup[17] = {68,0,0,2700};
    unsigned create[16] = {2000,2100,0,0,0,0x4000410,0,2200,2300,2500};
    assert(app.Store(2000,exe,sizeof exe) && app.Store(2100,folderCommand,sizeof folderCommand));
    assert(app.Store(2200,u"C:\\",8) && app.Store(2300,startup,sizeof startup));
    assert(app.Store(2700,u"Explorer",18));
    XpRuntime::standalone = false;
    unsigned menu[16] = {3,45,12,app.ThreadId()};
    assert(!app.XpUnicodeApi("SetWindowsHookExW",menu,result));
    assert(!app.XpUnicodeApi("CreateProcessW",create,result));
    unsigned watch[16] = {3000,1,0x17};
    assert(!app.XpUnicodeApi("FindFirstChangeNotificationW",watch,result));
    XpRuntime::standalone = true;
    {
        unsigned metrics[16] = {0x2d,108,3600};
        assert(app.Store(3600,&metrics[1],4));
        memset(app.memory+3604,0xff,108);
        assert(app.XpUnicodeApi("SystemParametersInfoW",metrics,result) && result);
        assert(app.Read32(3600) == 108 && app.Read32(3604) == 75 && app.Read32(3608) == 80);
        assert(app.Read32(3612) == 1 && app.Read32(3616) == unsigned(-11) && app.Read32(3632) == 400);
        assert(!memcmp(app.memory+3644,u"Tahoma",14) && app.Read32(3704) == 0 && app.Read32(3708) == ~0u);
        metrics[1] = 76;
        assert(!app.XpUnicodeApi("SystemParametersInfoW",metrics,result));
        unsigned msg[16] = {3000,0x401,1,3,2};
        app.threads[0].xp_pump.peek = 0xabc;
        assert(app.XpUnicodeApi("PeekMessageW",msg,result) && result == 8);
        assert(app.XpUnicodeApi("GetMessageW",msg,result) && result == 9);
        app.current_thread = 1;
        assert(app.XpUnicodeApi("PeekMessageW",msg,result) && result == 2);
        app.current_thread = 0;
        app.threads[0].xp_pump.peek = 0;
        assert(app.XpUnicodeApi("PeekMessageW",msg,result) && result == 2);
        unsigned atom[16] = {68000};
        assert(app.Store(atom[0],u"DirectUI",18));
        assert(app.XpUnicodeApi("AddAtomW",atom,result) && result == 0xc001);
        assert(app.XpUnicodeApi("FindAtomW",atom,result) && result == 0xc001);
        app.modules[0].path = XpCompat::Rundll;
        assert(!app.XpUnicodeApi("AddAtomW",atom,result));
        app.programs_panel = true;
        assert(app.XpUnicodeApi("AddAtomW",atom,result) && result == 0xc001);
        app.modules[0].path = "C:\\WINDOWS\\explorer.exe";
        atom[0] = 42;
        assert(app.XpUnicodeApi("AddAtomW",atom,result) && result == 42);
        unsigned name[16] = {0xc001,3200,9};
        assert(app.XpUnicodeApi("GetAtomNameW",name,result) && result == 8 && !app.temporary);
        assert(!memcmp(app.memory+3200,u"DirectUI",18));
    }
    unsigned directory[16] = {3000};
    assert(app.Store(3000,u"One",8));
    assert(app.XpUnicodeApi("FindFirstChangeNotificationW",watch,result) && result == 0x60002008);
    app.read_only = true;
    assert(app.XpUnicodeApi("FindFirstChangeNotificationW",watch,result) && result == ~0u && app.last_error == 3);
    app.read_only = false;
    assert(app.Store(3100,u"\x0101",4));
    watch[0] = 3100;
    assert(app.XpUnicodeApi("FindFirstChangeNotificationW",watch,result) && result == ~0u && app.last_error == 1113);
    watch[0] = 0;
    assert(app.XpUnicodeApi("FindFirstChangeNotificationW",watch,result) && result == ~0u && app.last_error == 87);
    assert(!app.temporary);
    unsigned absolute[16] = {3000,0,0,0};
    assert(app.XpUnicodeApi("GetFullPathNameW",absolute,result) && result == 7);
    absolute[1] = 6;
    absolute[2] = 3150;
    absolute[3] = 3170;
    assert(app.XpUnicodeApi("GetFullPathNameW",absolute,result) && result == 7);
    absolute[1] = 7;
    unsigned part = 0;
    assert(app.XpUnicodeApi("GetFullPathNameW",absolute,result) && result == 6);
    assert(!memcmp(app.memory+3150,u"C:\\One",14) && app.Read(3170,&part,4) && part == 3156);
    unsigned longName[16] = {3000,3150,4};
    assert(app.XpUnicodeApi("GetLongPathNameW",longName,result) && result == 3);
    assert(!memcmp(app.memory+3150,u"One",8));
    assert(app.XpUnicodeApi("GetShortPathNameW",longName,result) && result == 3);
    assert(!memcmp(app.memory+3150,u"ONE",8));
    assert(app.XpUnicodeApi("CreateDirectoryW",directory,result) && result && app.changes == 1);
    app.read_only = true;
    assert(app.XpUnicodeApi("RemoveDirectoryW",directory,result) && !result && app.changes == 1);
    app.read_only = false;
    directory[1] = 3100;
    assert(app.Store(3100,u"Two",8));
    assert(app.XpUnicodeApi("MoveFileW",directory,result) && result && app.changes == 2);
    assert(app.Store(3100,u"\x0101",4));
    assert(app.XpUnicodeApi("MoveFileW",directory,result) && !result && app.last_error == 1113);
    assert(app.changes == 2 && !app.temporary);
    app.read_only = true;
    assert(app.XpUnicodeApi("DeleteFileW",directory,result) && !result && app.changes == 2);
    app.read_only = false;
    assert(app.XpUnicodeApi("DeleteFileW",directory,result) && result && app.changes == 3);
    unsigned devices[] = {0,3500,96};
    assert(!app.Device("EncryptFileW",devices) && app.last_error==87);
    unsigned request[] = {3400};
    assert(app.Store(3400,u"C:\\file",16));
    assert(!app.Device("EncryptFileW",request) && app.last_error==6014);
    assert(app.Device("QueryDosDeviceW",devices)==7);
    assert(!memcmp(app.memory+3500,u"C:\0E:\0",14));
    devices[0] = 3400;
    assert(app.Store(3400,u"c:",6));
    constexpr char16_t diskName[] = u"\\Device\\HarddiskVolume1\0";
    assert(app.Device("QueryDosDeviceW",devices)==sizeof diskName / 2);
    assert(!memcmp(app.memory+3500,diskName,sizeof diskName));
    assert(app.Store(3400,u"E:",6));
    constexpr char16_t cdName[] = u"\\Device\\CdRom0\0";
    assert(app.Device("QueryDosDeviceW",devices)==sizeof cdName / 2);
    assert(!memcmp(app.memory+3500,cdName,sizeof cdName));
    devices[2] = 3;
    assert(!app.Device("QueryDosDeviceW",devices) && app.last_error==122);
    assert(app.Store(3400,u"Z:",6));
    assert(!app.Device("QueryDosDeviceW",devices) && app.last_error==2);
    unsigned volume[16] = {2200,3200,6,0,0,0,3300,6}, n = 0;
    assert(app.XpUnicodeApi("GetDiskFreeSpaceW",volume,result) && result);
    assert(app.Read(3200,&n,4) && n == 512);
    assert(app.XpUnicodeApi("GetDiskFreeSpaceExW",volume,result) && result);
    assert(app.Read(3200,&n,4) && n == 8192);
    assert(app.XpUnicodeApi("GetVolumeInformationW",volume,result) && result);
    assert(!memcmp(app.memory+3200,u"Label",12) && !memcmp(app.memory+3300,u"neoXP",12));
    volume[7] = 0;
    assert(app.XpUnicodeApi("GetVolumeInformationW",volume,result) && !result && app.last_error==111);
    volume[7] = 6;
    volume[6] = app.bytes-4;
    assert(app.XpUnicodeApi("GetVolumeInformationW",volume,result) && !result && app.last_error==87);
    volume[0] = 3100;
    assert(app.XpUnicodeApi("GetVolumeInformationW",volume,result) && !result && app.last_error==1113);
    assert(!app.temporary);
    const char16_t path[] = u"program.lnk";
    assert(app.Store(3000,path,sizeof path));
    unsigned fileArgs[16] = {3000,0x80000000,5,0,3};
    for (unsigned flags : {1u,4u,5u,7u,13u}) {
        fileArgs[2] = flags;
        assert(app.XpUnicodeApi("CreateFileW",fileArgs,result) && !app.temporary);
        assert(result == 0x100 + (flags < 8 ? flags & 3 : flags));
    }
    assert(app.XpUnicodeApi("SetWindowsHookExW",menu,result) && result == 123);
    menu[3] = 0;
    assert(!app.XpUnicodeApi("SetWindowsHookExW",menu,result));
    menu[3] = app.ThreadId();
    menu[0] = 4;
    assert(!app.XpUnicodeApi("SetWindowsHookExW",menu,result));
    assert(app.XpUnicodeApi("CreateProcessW",create,result) && result && !app.temporary);
    startup[3] = 3000;
    startup[11] = 0x800;
    assert(app.Store(2300,startup,sizeof startup));
    assert(app.XpUnicodeApi("CreateProcessW",create,result) && result && !app.temporary);
    startup[3] = 2700;
    startup[11] = 0;
    assert(app.Store(2300,startup,sizeof startup));
    create[6] = 3000;
    assert(app.XpUnicodeApi("CreateProcessW",create,result) && !result && app.last_error == 50);
    create[6] = 0;
    constexpr char16_t launcher[] = u"C:\\WINDOWS\\system32\\rundll32.exe";
    constexpr char16_t panel[] = u"rundll32 shell32.dll,Control_RunDLL sysdm.cpl";
    assert(app.Store(2000,launcher,sizeof launcher) && app.Store(2100,panel,sizeof panel));
    assert(app.XpUnicodeApi("CreateProcessW",create,result) && result && !app.temporary);
    constexpr char16_t control[] = u"C:\\WINDOWS\\system32\\control.exe";
    constexpr char16_t parameters[] = u"control sysdm.cpl";
    assert(app.Store(2000,control,sizeof control) && app.Store(2100,parameters,sizeof parameters));
    assert(app.XpUnicodeApi("CreateProcessW",create,result) && result && !app.temporary);
    constexpr char16_t verifier[] = u"C:\\WINDOWS\\system32\\verclsid.exe";
    constexpr char16_t otherVerifier[] = u"C:\\Temp\\verclsid.exe";
    assert(app.Store(2000,verifier,sizeof verifier) && app.Store(2100,u"verclsid.exe",26));
    assert(app.XpUnicodeApi("CreateProcessW",create,result) && result && !app.temporary);
    assert(app.Store(2000,otherVerifier,sizeof otherVerifier));
    assert(app.XpUnicodeApi("CreateProcessW",create,result) && !result && app.last_error == 50 && !app.temporary);
    assert(app.Store(2000,u"C:\\Other.exe",26));
    assert(app.XpUnicodeApi("CreateProcessW",create,result) && !result && app.last_error == 50 && !app.temporary);
    unsigned extract[16] = {2000,0,2250,0,1};
    assert(app.Store(2000,u"icons.dll",20));
    assert(app.XpUnicodeApi("PrivateExtractIconExW",extract,result) && result == 1);
    unsigned icon = 0;
    assert(app.Read(2250,&icon,4) && icon == 42 && !app.temporary);
    extract[2] = sizeof app.memory-3;
    assert(!app.XpUnicodeApi("PrivateExtractIconExW",extract,result) && !app.temporary);
    const unsigned insertVerb[16] = {1,0,0x400,7,3100};
    assert(app.Store(3100,u"&Open",12));
    assert(app.XpUnicodeApi("InsertMenuW",insertVerb,result) && result && !app.temporary);
    unsigned readVerb[16] = {1,0,0,0,0x400};
    assert(app.XpUnicodeApi("GetMenuStringW",readVerb,result) && result == 5);
    readVerb[2] = 3100;
    readVerb[3] = 4;
    assert(app.XpUnicodeApi("GetMenuStringW",readVerb,result) && result == 3);
    assert(!memcmp(app.memory+3100,u"&Op",8) && app.memory[3108] == 'n' && !app.temporary);
    readVerb[3] = 6;
    assert(app.XpUnicodeApi("GetMenuStringW",readVerb,result) && result == 5);
    assert(!memcmp(app.memory+3100,u"&Open",12) && !app.temporary);
    unsigned cwd[16] = {};
    assert(app.XpUnicodeApi("GetCurrentDirectoryW",cwd,result) && result == 4);
    cwd[0] = 4; cwd[1] = 3350;
    assert(app.XpUnicodeApi("GetCurrentDirectoryW",cwd,result) && result == 3);
    assert(!memcmp(app.memory+3350,u"C:\\",8) && !app.temporary);
    const unsigned semaphore[16] = {0,0,65535,0};
    assert(app.XpUnicodeApi("CreateSemaphoreW",semaphore,result) && result == 0x800);
    const unsigned lookup[16] = {3200,3250,0x8fffffffu,3300};
    assert(app.Store(3200,u"Shell",12) && app.Store(3250,u"Color",12));
    assert(app.Store(3300,u"desktop.ini",24));
    assert(app.XpUnicodeApi("GetPrivateProfileIntW",lookup,result) && result == lookup[2]);
    assert(!app.temporary);
}
