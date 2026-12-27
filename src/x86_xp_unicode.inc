// SPDX-License-Identifier: GPL-2.0-or-later
// Limited Unicode entry points for XP programs running above the
// 9x USER implementation. The existing handlers own all guest windows.
// Text in these dialogs is limited to the installed ANSI code page.
#include <string>
#include "x86_xp_compat.h"
#include "xp_nt_version.h"
#include "xp_runtime.h"
#include "win98_win16_controls.h"
namespace X86
{
bool Application::XpUnicodeApi(ApiName name, const unsigned *args, unsigned &result)
{
    // The compatibility launcher also hosts the installed XP control panel.
    // Unrelated applets loaded by that launcher retain their own API paths.
    if (!XpRuntime::standalone && !XpCompat::Program(modules[0].path) &&
        (strcasecmp(modules[0].path, "C:\\WINDOWS\\RUNDLL32.EXE") ||
         FindModule("C:\\WINDOWS\\system32\\sysdm.cpl") == ModuleCapacity))
        return false;

    unsigned a[16];
    memcpy(a, args, sizeof a);
    struct Scratch {
        Application &app;
        unsigned addresses[12] = {}, used = 0;
        ~Scratch() { while (used) app.Free(addresses[--used]); }
        unsigned Make(unsigned size) {
            if (used == sizeof addresses / sizeof addresses[0]) return 0;
            const auto ptr = app.Allocate(size);
            if (ptr) addresses[used++] = ptr;
            return ptr;
        }
    } scratch{*this};
    // An integer resource ID needs no conversion. Bound each string before
    // allocating space in the guest, including for explicit DrawText counts.
    auto narrow = [&](unsigned &p, bool resource = false, unsigned length = ~0u, bool exact = false) {
        if (!p || (resource && p <= 65535)) return true;
        if (length != ~0u && length > 65535) return false;
        std::string text;
        for (unsigned i = 0; i != length; ++i) {
            unsigned short ch = 0;
            if (i > 65535 || p > ~0u - 2 * i - 1 || !Read(p + 2 * i, &ch, 2)) return false;
            if (!ch && length == ~0u) break;
            const unsigned byte = AnsiNarrow(ch);
            if (exact && AnsiWide(byte) != ch) return false;
            text.push_back(char(byte));
        }
        const unsigned bytes = unsigned(text.size()) + 1;
        p = scratch.Make(bytes);
        return p && Store(p, text.c_str(), bytes);
    };
    auto widen = [&](unsigned dest, unsigned source, unsigned capacity) {
        if (!dest || !source || !capacity || capacity > 131072 || dest > ~0u - 2 * capacity ||
            source > ~0u - capacity) return false;
        for (unsigned i = 0; i < capacity; ++i) {
            unsigned char ch = 0;
            if (i + 1 < capacity && !Read(source + i, &ch, 1)) return false;
            const unsigned short w = AnsiWide(ch);
            if (!Store(dest + 2 * i, &w, 2)) return false;
            if (!ch) break;
        }
        return true;
    };
    auto textOut = [&](const char *api, unsigned slot, unsigned sizeSlot) {
        const unsigned dest = a[slot], size = a[sizeSlot];
        if (!dest || !size || size > 32768 || dest > ~0u - 2 * size) return false;
        a[slot] = scratch.Make(size);
        if (!a[slot]) return false;
        result = Api(api, a);
        return result < size && widen(dest, a[slot], result + 1);
    };
    // LOGFONT has the same 28-byte prefix in each layout. Its fixed
    // lfFaceName array has room for 32 characters, including the NUL.
    auto widenFont = [&](unsigned dest, unsigned source, unsigned size = 92) {
        unsigned char font[60], wide[92] = {};
        if (!Read(source, font, sizeof font) || size > sizeof wide) return false;
        memcpy(wide, font, 28);
        for (unsigned i = 0; i < 31 && font[28 + i]; ++i) {
            const unsigned short ch = AnsiWide(font[28 + i]);
            memcpy(wide + 28 + 2 * i, &ch, 2);
        }
        return Store(dest, wide, size);
    };
    const char *ansi = nullptr;
    switch (name.id)
    {
#include "x86_xp_version.inc"
#include "x86_xp_volume.inc"
    API_CASE("CharNextW") {
        unsigned short ch = 0;
        if (!a[0] || !Read(a[0], &ch, 2)) return false;
        result = a[0] + (ch ? 2 : 0);
        return true;
    }
    API_CASE("CharUpperW")
    API_CASE("CharLowerW") {
        const char *api = API_IS(name, "CharUpperW") ? "CharUpperA" : "CharLowerA";
        auto change = [&](unsigned ch) {
            const unsigned byte = AnsiNarrow(ch);
            return ch && AnsiWide(byte) == ch ? AnsiWide(Api(api, &byte) & 255) : ch;
        };
        // Win32 accepts either a single character or a pointer to a string.
        if (a[0] <= 65535) {
            result = change(a[0]);
            return true;
        }
        for (unsigned i = 0; i <= 32767; ++i) {
            unsigned short ch = 0;
            if (a[0] > ~0u - 2 * i - 1 || !Read(a[0] + 2 * i, &ch, 2)) return false;
            if (!ch) { result = a[0]; return true; }
            ch = change(ch);
            if (!Store(a[0] + 2 * i, &ch, 2)) return false;
        }
        return false;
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
    // XP's DUSER registers gadget classes in the process-local atom table.
    // Keep their names and reference counts shared with DeleteAtom.
    API_CASE("AddAtomW")
    API_CASE("FindAtomW")
    API_CASE("GetAtomNameW")
        if (!XpRuntime::standalone || (strcasecmp(modules[0].path, "C:\\WINDOWS\\explorer.exe") &&
            (!XpCompat::Launcher(modules[0].path) || FindModule(XpCompat::AppWiz)==ModuleCapacity))) return false;
        if (API_IS(name,"GetAtomNameW")) return textOut("GetAtomNameA", 1, 2);
        if (!narrow(a[0], true, ~0u, true)) return false;
        ansi = API_IS(name,"AddAtomW") ? "AddAtomA" : "FindAtomA";
        break;
    API_CASE("CreateEventW")
        if (!narrow(a[3])) return false;
        ansi = "CreateEventA";
        break;
    API_CASE("CreateFileMappingW")
        if (!narrow(a[5], false, ~0u, true)) return false;
        ansi = "CreateFileMappingA";
        break;
    API_CASE("FindFirstChangeNotificationW") {
        // XP's notification worker waits on every handle except
        // INVALID_HANDLE_VALUE. The 9x Unicode stub returns zero, which
        // breaks that wait and tears down the worker while it is in use.
        if (!XpRuntime::standalone) return false;
        if (!a[0] || !narrow(a[0],false,~0u,true)) {
            last_error = a[0] ? 1113 : 87;
            result = ~0u;
            return true;
        }
        ansi = "FindFirstChangeNotificationA";
        break;
    }
    API_CASE("FindFirstFileW")
    API_CASE("FindFirstFileExW")
    API_CASE("FindNextFileW") {
        const bool first = !API_IS(name,"FindNextFileW"), extended = API_IS(name,"FindFirstFileExW");
        if (first && !narrow(a[0], false, ~0u, true)) {
            result = ~0u;
            last_error = 1113;
            return true;
        }
        const unsigned at = extended ? 2 : 1, dest = a[at];
        const unsigned out = a[at] = scratch.Make(320);
        if (!dest || !virtual_memory.Access(dest,592,true) || !out) {
            result = first ? ~0u : 0;
            last_error = out ? 87 : 8;
            return true;
        }
        result = extended ? FileApi("FindFirstFileExA",a) : Api(first ? "FindFirstFileA" : "FindNextFileA",a);
        if (first ? result == ~0u : result == 0) return true;
        // WIN32_FIND_DATA starts with the same 44 bytes in both layouts.
        unsigned fields[11];
        return Read(out, fields, sizeof fields) && Store(dest, fields, sizeof fields) &&
               widen(dest + 44, out + 44, 260) && widen(dest + 564, out + 304, 14);
    }
    API_CASE("GetFileAttributesExW")
    API_CASE("SetFileAttributesW")
    API_CASE("CreateDirectoryExW") {
        if (!narrow(a[0],false,~0u,true) ||
            (API_IS(name,"CreateDirectoryExW") && !narrow(a[1],false,~0u,true))) {
            result = 0;
            last_error = 1113;
            return true;
        }
        ansi = API_IS(name,"GetFileAttributesExW") ? "GetFileAttributesExA" :
               API_IS(name,"SetFileAttributesW") ? "SetFileAttributesA" : "CreateDirectoryExA";
        break;
    }
    API_CASE("GetLongPathNameW")
    API_CASE("GetShortPathNameW")
    API_CASE("GetFullPathNameW") {
        // URLMON canonicalizes local shell paths before evaluating the
        // installed zone policy. Translate the returned filename pointer
        // back into the caller's UTF-16 buffer, never into scratch space.
        result = 0;
        const bool full = API_IS(name,"GetFullPathNameW");
        const unsigned dest = a[full ? 2 : 1], capacity = a[full ? 1 : 2], leaf = full ? a[3] : 0;
        if (!a[0] || (capacity && !dest)) { last_error = 87; return true; }
        if (!narrow(a[0],false,~0u,true)) { last_error = 1113; return true; }
        const unsigned out = scratch.Make(264);
        if (!out) { last_error = 8; return true; }
        unsigned part = 0;
        if (leaf && !Store(out+260,&part,4)) { last_error = 87; return true; }
        const unsigned args[16] = {a[0],full ? 260u : out,full ? out : 260u,leaf ? out+260 : 0};
        const unsigned size = Api(full ? "GetFullPathNameA" :
            API_IS(name,"GetLongPathNameW") ? "GetLongPathNameA" : "GetShortPathNameA",args);
        if (!size) return true;
        if (size >= 260) { last_error = 206; return true; }
        if (size >= capacity) { result = size+1; return true; }
        if (!virtual_memory.Access(dest,2*(size+1),true) ||
            (leaf && !virtual_memory.Access(leaf,4,true))) { last_error = 87; return true; }
        if (leaf && (!Read(out+260,&part,4) || (part && part-out > size))) {
            last_error = 87;
            return true;
        }
        if (part) part = dest+2*(part-out);
        if (!widen(dest,out,size+1) || (leaf && !Store(leaf,&part,4))) {
            last_error = 87;
            return true;
        }
        result = size;
        return true;
    }
    API_CASE("CreateDirectoryW")
    API_CASE("RemoveDirectoryW")
    API_CASE("MoveFileW") {
        // Desktop New Folder and in-place rename use the same mounted
        // store as Explorer. Reject a lossy name on either side of a move.
        const bool move = API_IS(name,"MoveFileW");
        if (!a[0] || (move && !a[1])) {
            result = 0;
            last_error = 87;
            return true;
        }
        if (!narrow(a[0],false,~0u,true) || (move && !narrow(a[1],false,~0u,true))) {
            result = 0;
            last_error = 1113;
            return true;
        }
        ansi = move ? "MoveFileA" :
               API_IS(name,"CreateDirectoryW") ? "CreateDirectoryA" : "RemoveDirectoryA";
        result = Api(ansi,a);
        if (result && XpRuntime::standalone && !strcasecmp(modules[0].path,"C:\\WINDOWS\\explorer.exe")) {
            const unsigned changed[] = {a[0],move ? a[1] : 0};
            XpExplorerApi("XPDesktopChanged",changed);
        }
        return true;
    }
    API_CASE("CreateFileW")
    API_CASE("GetFileAttributesW")
    API_CASE("DeleteFileW")
        // Notepad does not check the result of EM_SETHANDLE. If its document
        // could not be represented, Save must never write the placeholder.
        if (XpCompat::Notepad(modules[0].path) &&
            (API_IS(name, "DeleteFileW") ||
             (API_IS(name, "CreateFileW") && ((a[1] & 0x50000000) || a[4] != 3)))) {
            for (const auto &entry : edit_handles) if (entry.hwnd && entry.blocked) {
                last_error = 5; // ERROR_ACCESS_DENIED
                result = API_IS(name, "DeleteFileW") ? 0 : ~0u;
                return true;
            }
        }
        // A lossy filename conversion could overwrite a different file.
        if (!narrow(a[0], false, ~0u, true)) {
            result = API_IS(name, "DeleteFileW") ? 0 : ~0u;
            last_error = 1113; // ERROR_NO_UNICODE_TRANSLATION
            return true;
        }
        // XP opens shortcuts and wallpaper streams with FILE_SHARE_DELETE.
        // The store reserves exclusive access for pending deletion.
        // Keep the read/write sharing bits on ordinary opens.
        if (XpRuntime::standalone && API_IS(name,"CreateFileW") && a[2] <= 7) a[2] &= ~4u;
        if (XpRuntime::standalone && API_IS(name,"DeleteFileW") &&
            !strcasecmp(modules[0].path,"C:\\WINDOWS\\explorer.exe")) {
            result = Api("DeleteFileA",a);
            const unsigned changed[] = {a[0],0};
            if (result) XpExplorerApi("XPDesktopChanged",changed);
            return true;
        }
        ansi = API_IS(name, "CreateFileW") ? "CreateFileA" :
               API_IS(name, "DeleteFileW") ? "DeleteFileA" : "GetFileAttributesA";
        break;
    API_CASE("CompareStringW")
        if (a[1] & 0x10000000) { // NORM_STOP_ON_NULL, used in XP Notepad searches
            for (unsigned slot : {2u, 4u}) {
                if (!a[slot] || a[slot + 1] == ~0u) continue;
                if (a[slot + 1] > 65535 || a[slot] > ~0u - 2 * a[slot + 1]) return false;
                for (unsigned i = 0; i < a[slot + 1]; ++i) {
                    unsigned short ch = 0;
                    if (!Read(a[slot] + 2 * i, &ch, 2)) return false;
                    if (!ch) { a[slot + 1] = i; break; }
                }
            }
            a[1] &= ~0x10000000u;
        }
        if (!narrow(a[2], false, a[3]) || !narrow(a[4], false, a[5])) return false;
        ansi = "CompareStringA";
        break;
    API_CASE("GetProfileStringW")
        if (!a[0] || !a[1] || !narrow(a[0]) || !narrow(a[1]) || !narrow(a[2])) return false;
        return textOut("GetProfileStringA", 3, 4);
    API_CASE("GetProfileIntW")
        if (!narrow(a[0]) || !narrow(a[1])) return false;
        ansi = "GetProfileIntA";
        break;
    API_CASE("GetTimeFormatW")
    API_CASE("GetDateFormatW") {
        // The formatted count includes the terminator, even on a size query.
        if (!narrow(a[3])) return false;
        const unsigned dest = a[4], capacity = a[5];
        if (capacity && dest) {
            if (capacity > 65536 || !(a[4] = scratch.Make(capacity))) return false;
        }
        result = Api(API_IS(name, "GetDateFormatW") ? "GetDateFormatA" : "GetTimeFormatA", a);
        return !capacity || !result || (result <= capacity && widen(dest, a[4], result));
    }
    API_CASE("WriteProfileStringW")
        if (!narrow(a[0]) || !narrow(a[1]) || !narrow(a[2])) return false;
        ansi = "WriteProfileStringA";
        break;
    API_CASE("LoadStringW") return textOut("LoadStringA", 2, 3);
    API_CASE("FormatMessageW")
        if (a[0] == 0x500 && a[1] && a[4] && a[5] <= 32768 && narrow(a[1])) {
            // ALLOCATE_BUFFER | FROM_STRING. FormatMessageA knows
            // explicit wide inserts, make the W default explicit too.
            const char *p = ReadString(a[1]);
            std::string fmt;
            while (*p && fmt.size() < 8192) {
                const char c = *p++;
                fmt += c;
                if (c != '%' || !*p) continue;
                const char token = *p++;
                fmt += token;
                if (token < '1' || token > '9') continue;
                if (*p >= '0' && *p <= '9') fmt += *p++;
                if (*p != '!') fmt += "!ls!";
                else if (!strncmp(p,"!s!",3)) { fmt += "!ls!"; p += 3; }
            }
            if (*p || fmt.size() >= 8192) return false;
            a[1] = scratch.Make(unsigned(fmt.size()) + 1);
            const unsigned output = a[4], minimum = a[5];
            a[4] = scratch.Make(8192);
            a[5] = 8192;
            a[0] &= ~0x100u;
            if (!a[4] || !a[1] || !Store(a[1],fmt.c_str(),unsigned(fmt.size())+1)) return false;
            result = FormatMessage(a);
            if (!result) return true;
            const unsigned size = minimum > result ? minimum : result + 1;
            const unsigned wide = Allocate(2 * size);
            if (!wide || !widen(wide,a[4],result+1) || !Store(output,&wide,4)) {
                if (wide) Free(wide);
                result = 0;
            }
            return true;
        }
        // ShellExecute supplies a va_list even for messages without any
        // inserts. The XP messages for these three errors are literal.
        if (XpRuntime::standalone && (a[0] & ~255u) == 0x1000 &&
            (a[2] == 2 || a[2] == 3 || a[2] == 50)) a[6] = 0;
        // System error text with no caller-supplied string arguments.
        if ((a[0] & ~255u) != 0x1200 && ((a[0] & ~255u) != 0x1000 || a[6])) return false;
        return textOut("FormatMessageA", 4, 5);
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
    API_CASE("CreateFontIndirectW") {
        unsigned char font[60] = {};
        unsigned short face[32];
        if (!a[0] || a[0] > ~0u - 92 || !Read(a[0], font, 28) || !Read(a[0] + 28, face, sizeof face))
            return false;
        for (unsigned i = 0; i < 31 && face[i]; ++i) font[28 + i] = AnsiNarrow(face[i]);
        a[0] = scratch.Make(sizeof font);
        if (!a[0] || !Store(a[0], font, sizeof font)) return false;
        ansi = "CreateFontIndirectA";
        break;
    }
    API_CASE("GetObjectW") {
        if (Api("GetObjectType", a) != 6) { // Only OBJ_FONT changes layout.
            ansi = "GetObjectA";
            break;
        }
        if (!a[2]) { result = 92; return true; }
        const unsigned dest = a[2], capacity = a[1];
        a[1] = 60;
        a[2] = scratch.Make(60);
        if (!a[2]) return false;
        result = Api("GetObjectA", a);
        if (!result) return true;
        result = capacity < 92 ? capacity : 92;
        return widenFont(dest, a[2], result);
    }
    API_CASE("GetTextFaceW")
        if (a[2]) return textOut("GetTextFaceA", 2, 1);
        a[1] = 32;
        a[2] = scratch.Make(32);
        if (!a[2]) return false;
        result = Api("GetTextFaceA", a);
        if (result) ++result;
        return true;
    API_CASE("GetTextMetricsW") {
        const unsigned dest = a[1];
        unsigned char metrics[56], wide[60] = {};
        if (!dest || !(a[1] = scratch.Make(sizeof metrics))) return false;
        result = Api("GetTextMetricsA", a);
        if (!result) return true;
        if (!Read(a[1], metrics, sizeof metrics)) return false;
        memcpy(wide, metrics, 44);
        for (unsigned i = 0; i < 4; ++i) {
            const unsigned short ch = AnsiWide(metrics[44 + i]);
            memcpy(wide + 44 + 2 * i, &ch, 2);
        }
        memcpy(wide + 52, metrics + 48, 5);
        return Store(dest, wide, sizeof wide);
    }
    API_CASE("RegisterClassExW")
    API_CASE("RegisterClassW") {
        const bool extended = API_IS(name, "RegisterClassExW");
        unsigned wc[12] = {};
        const unsigned size = extended ? 48 : 40;
        const unsigned menu = extended ? 9 : 8;
        if (!Read(a[0], wc, size) || !narrow(wc[menu], true) || !narrow(wc[menu + 1], true)) return false;
        // CS_DROPSHADOW is an XP visual effect. The 9x class provider
        // stores a 16-bit style and rejects the whole class otherwise.
        wc[extended ? 1 : 0] &= ~0x20000u;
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
    API_CASE("PrivateExtractIconExW") {
        if (!a[0] || !narrow(a[0],false,~0u,true)) return false;
        if (a[1] != ~0u && (a[2] || a[3]) &&
            (a[4] > ~0u/4 || (a[2] && !virtual_memory.Access(a[2],a[4]*4,true)) ||
             (a[3] && !virtual_memory.Access(a[3],a[4]*4,true)))) return false;
        result = ShellIconApi("ExtractIconExA",a);
        return true;
    }
    API_CASE("LoadImageW") ansi = "LoadImageA"; break;
    API_CASE("LoadCursorW") ansi = "LoadCursorA"; break;
    API_CASE("LoadMenuW") ansi = "LoadMenuA"; break;
    API_CASE("LoadAcceleratorsW") ansi = "LoadAcceleratorsA"; break;
    API_CASE("DialogBoxParamW") ansi = "DialogBoxParamA"; break;
    API_CASE("CreateDialogParamW") ansi = "CreateDialogParamA"; break;
    // Both W and A indirect calls carry the binary DLGTEMPLATE. Strings
    // embedded in the template are UTF-16 for either entry point.
    API_CASE("CreateDialogIndirectParamW") ansi = "CreateDialogIndirectParamA"; break;
    API_CASE("DialogBoxIndirectParamW") ansi = "DialogBoxIndirectParamA"; break;
    API_CASE("SetWindowsHookExW")
        // The XP menu band uses WH_GETMESSAGE to route clicks from
        // BaseBar to its child menus. MSG has the same layout for A/W.
        // Only handle the current guest Explorer thread.
        if (!XpRuntime::standalone || a[0] != 3 || a[3] != ThreadId() ||
            strcasecmp(modules[0].path,"C:\\WINDOWS\\explorer.exe")) return false;
        ansi = "SetWindowsHookExA";
        break;
    // USER already translated text before entering a subclass procedure.
    // Forwarding the message to the original control must preserve its buffer.
    API_CASE("CallWindowProcW") ansi = "CallWindowProcA"; break;
    API_CASE("DefWindowProcW") ansi = "DefWindowProcA"; break;
    API_CASE("SendMessageW")
        if (a[1] >= 0x140 && a[1] <= 0x161 && User::CommonControl(a[0]) == 6 &&
            Win98Win16Controls::MessageBuffer(6, a[1], User::Style(a[0])) == Win98Win16Controls::StringIn &&
            !narrow(a[3])) return false;
        if ((a[1] == 0xc || a[1] == 0xc2) && !narrow(a[3])) return false; // WM_SETTEXT, EM_REPLACESEL
        if (a[1] == 0xd) return textOut("SendMessageA", 3, 2); // WM_GETTEXT
        // Include LB_INSERTSTRING from XP's Hardware Profiles. An owner-drawn
        // control without LBS_HASSTRINGS receives the original item DWORD.
        if (a[1] >= 0x180 && a[1] <= 0x1ad && User::CommonControl(a[0]) == 4 &&
            Win98Win16Controls::ListBuffer(a[1], User::Style(a[0])) == Win98Win16Controls::StringIn &&
            !narrow(a[3])) return false;
        if ((a[1] == 0xbc || a[1] == 0xbd) && User::IsEdit(a[0])) {
            // A Unicode multiline edit exposes a UTF-16 HLOCAL to its owner.
            // The host keeps ANSI text internally and expands CRLF on read.
            EditHandle *record = nullptr;
            for (auto &entry : edit_handles) {
                if (entry.hwnd == a[0]) { record = &entry; break; }
                if (!record && !entry.hwnd) record = &entry;
            }
            if (!record) return false;
            if (a[1] == 0xbc) { // EM_SETHANDLE
                unsigned source = Api("LocalLock", a + 2);
                bool converted = false;
                if (source) {
                    converted = narrow(source, false, ~0u, true);
                    Api("LocalUnlock", a + 2);
                }
                unsigned set[] = {a[0], 0x0c, 0, source};
                result = converted ? Api("SendMessageA", set) : 0;
                if (!result && !XpCompat::Notepad(modules[0].path)) return false;
                if (!result || record->blocked) {
                    const unsigned readOnly[] = {a[0], 0xcf, !result, 0}; // EM_SETREADONLY
                    Api("SendMessageA", readOnly);
                }
                *record = {a[0], a[2], !result};
                if (!result) {
                    // Preserve the original HLOCAL. File > New and File > Open
                    // both supply a fresh buffer and restore editing.
                    constexpr char notice[] =
                        "neoXP cannot display this file in Notepad.\r\n"
                        "It exceeds 65,535 characters or uses unsupported characters.\r\n"
                        "Your file is unchanged. Use File > New or File > Open to continue.";
                    set[3] = scratch.Make(sizeof notice);
                    if (set[3] && Store(set[3], notice, sizeof notice)) Api("SendMessageA", set);
                }
                return true;
            }
            if (record->blocked) { result = record->memory; return true; }
            const unsigned length[] = {a[0], 0x0e, 0, 0}; // WM_GETTEXTLENGTH
            const unsigned count = Api("SendMessageA", length) + 1;
            // Expanding lone line feeds can double the in-memory count.
            if (!count || count > 131072) return false;
            const unsigned text = scratch.Make(count);
            if (!text) return false;
            const unsigned get[] = {a[0], 0x0d, count, text};
            if (Api("SendMessageA", get) + 1 != count) return false;
            unsigned handle = record->memory;
            const unsigned capacity = handle ? Api("LocalSize", &handle) : 0;
            if (capacity < 2 * count) {
                const unsigned alloc[] = {2, 2 * count}, grow[] = {handle, 2 * count, 2};
                handle = capacity ? Api("LocalReAlloc", grow) : Api("LocalAlloc", alloc);
                if (!handle) return false;
            }
            *record = {a[0], handle};
            const unsigned output = Api("LocalLock", &handle);
            if (!output) return false;
            const bool converted = widen(output, text, count);
            Api("LocalUnlock", &handle);
            result = converted ? handle : 0;
            return true;
        }
        ansi = "SendMessageA";
        break;
    API_CASE("SetWindowLongW") ansi = "SetWindowLongA"; break;
    API_CASE("GetWindowLongW") ansi = "GetWindowLongA"; break;
    API_CASE("RegisterWindowMessageW")
        if (!narrow(a[0])) return false;
        ansi = "RegisterWindowMessageA";
        break;
    API_CASE("PostMessageW") ansi = "PostMessageA"; break;
    API_CASE("GetMessageW")
    API_CASE("PeekMessageW") {
        const bool get = API_IS(name,"GetMessageW");
        const unsigned peek = threads[current_thread].xp_pump.peek;
        if (XpRuntime::standalone && peek) {
            const unsigned request[] = {a[0],a[1],a[2],a[3],get ? 1u : a[4],get};
            result = Call(peek,request,6);
            return true;
        }
        ansi = get ? "GetMessageA" : "PeekMessageA";
        break;
    }
    API_CASE("DispatchMessageW") ansi = "DispatchMessageA"; break;
    API_CASE("TranslateAcceleratorW") ansi = "TranslateAcceleratorA"; break;
    API_CASE("IsDialogMessageW") ansi = "IsDialogMessageA"; break;
#include "x86_xp_shell_unicode.inc"
#include "x86_xp_registry.inc"
#include "x86_xp_dialog.inc"
    default: return false;
    }
    if ((!strncmp(ansi, "Load", 4) || API_IS(name, "DialogBoxParamW") ||
         API_IS(name, "CreateDialogParamW")) && !narrow(a[1], true)) return false;
    result = Api(ansi, a);
    return true;
}
} // namespace X86
