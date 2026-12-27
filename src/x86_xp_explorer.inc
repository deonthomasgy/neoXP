// SPDX-License-Identifier: GPL-2.0-or-later
// Additional XP imports used by Explorer. The 9x shell and its libraries
// retain their existing exports and ordinal tables.
#include "xp_luna_draw.h"
#include "xp_luna_shell.h"
#include "xp_luna_panel.h"
#include "xp_start.h"
#include "xp_notify.h"
#include "xp_file_transfer.h"
#include "xp_automation_date.h"
#include "xp_start_dialog.h"
#include "xp_search_band.h"
namespace X86
{
unsigned Application::XpExplorerImport(const char *dll, const char *name, unsigned ordinal)
{
    struct Entry {
        const char *dll, *name;
        unsigned argc, ordinal = 0;
    };
    if (XpRuntime::standalone) {
        // Let XP SHLWAPI implement thread lifetime, IInputObject focus
        // and accelerator routing, and IStream PIDL serialization.
        if (Same(dll,"SHLWAPI.DLL") && (name ? !strcmp(name,"SHCreateThreadRef") :
                ordinal == 478 || ordinal == 479 || ordinal == 509 || ordinal == 512 || ordinal == 513))
            return 0;
        static constexpr Entry standalone[] = {
#include "x86_xp_boot_imports.inc"
        };
        for (const auto &e : standalone) {
            const bool byName = name && (!e.ordinal || Same(dll, "OLEAUT32.DLL")) && !strcmp(e.name, name);
            if (!Same(dll, e.dll) || (!byName && (name || !ordinal || e.ordinal != ordinal))) continue;
            if (const auto slot = FindImport("NEOXP.EXPLORER", e.name)) return GateBase + 16*(slot-1);
            return NewImport("NEOXP.EXPLORER", e.name, e.argc);
        }
    }
    static constexpr Entry extensions[] = {
        {"BROWSEUI.DLL", "UEMRegisterNotify", 2, 118},
        {"KERNEL32.DLL", "CreateEventW", 4},
        {"KERNEL32.DLL", "CreateJobObjectW", 2},
        {"KERNEL32.DLL", "GetModuleHandleExW", 3},
        {"KERNEL32.DLL", "UnregisterWait", 1},
        {"KERNEL32.DLL", "AssignProcessToJobObject", 2},
        {"KERNEL32.DLL", "GetSystemWindowsDirectoryW", 2},
        {"KERNEL32.DLL", "DelayLoadFailureHook", 2},
        {"KERNEL32.DLL", "SetInformationJobObject", 4},
        {"KERNEL32.DLL", "ActivateActCtx", 2},
        {"KERNEL32.DLL", "DeactivateActCtx", 2},
        {"KERNEL32.DLL", "RegisterWaitForSingleObject", 6},
        {"NTDLL.DLL", "NtQueryInformationProcess", 5},
        {"USERENV.DLL", "GetProfileType", 1},
        {"SHELL32.DLL", "SHGetSetSettings", 3, 68},
        {"SHLWAPI.DLL", "AssocCreate", 6},
        {"OLE32.DLL", "CoCreateInstance", 5},
        {"WINSTA.DLL", "WinStationRegisterConsoleNotification", 3},
        {"WINSTA.DLL", "WinStationUnRegisterConsoleNotification", 2},
        {"WINSTA.DLL", "WinStationSetInformationW", 5},
        {"SHELL32.DLL", "SHMapIDListToImageListIndexAsync", 9, 148},
        {"SHELL32.DLL", "SHGetUserPicturePathW", 3, 233},
        {"SHELL32.DLL", "SHTestTokenPrivilegeW", 2, 236},
        {"SHELL32.DLL", "SHGetUserDisplayName", 2, 241},
        {"SHELL32.DLL", "SHTestTokenMembership", 2, 245},
        {"SHELL32.DLL", "DisconnectWindowsDialog", 1, 254},
        {"SHELL32.DLL", "SHGetImageList", 3, 727},
        {"SHELL32.DLL", "SHCreateSessionKey", 2, 723},
        {"SHELL32.DLL", "SHParseDarwinIDFromCacheW", 2, 719},
        {"SHELL32.DLL", "SHReValidateDarwinCache", 0, 732},
        {"SHELL32.DLL", "SHParseDisplayName", 5},
        {"SHELL32.DLL", "SHLimitInputEdit", 2, 747},
        {"SHELL32.DLL", "SHRegisterDarwinLink", 3, 731},
        {"SHELL32.DLL", "CheckDiskSpace", 0, 733},
        {"SHELL32.DLL", "CheckStagingArea", 0, 753},
        {"SHLWAPI.DLL", "SHCreateThreadRef", 2},
        {"SHLWAPI.DLL", "IsOS", 1, 437},
        {"SHLWAPI.DLL", "IUnknown_TranslateAcceleratorIO", 2, 478},
        {"SHLWAPI.DLL", "IUnknown_UIActivateIO", 3, 479},
        {"SHLWAPI.DLL", "IUnknown_OnFocusChangeIS", 3, 509},
        {"SHLWAPI.DLL", "IStream_ReadPidl", 2, 512},
        {"SHLWAPI.DLL", "IStream_WritePidl", 2, 513},
        {"SHLWAPI.DLL", "SHAreIconsEqual", 2, 548},
        {"SHLWAPI.DLL", "SHLWAPI_563", 0, 563},
        {"USER32.DLL", "AllowSetForegroundWindow", 1},
        {"USER32.DLL", "LockSetForegroundWindow", 1},
        {"USER32.DLL", "IsHungAppWindow", 1},
        {"USER32.DLL", "SendMessageW", 4},
        {"USER32.DLL", "InternalGetWindowText", 3},
        {"USER32.DLL", "PrintWindow", 3},
        {"UXTHEME.DLL", "GetThemeBackgroundContentRect", 6},
        {"UXTHEME.DLL", "GetThemeBool", 5},
        {"UXTHEME.DLL", "GetThemePartSize", 7},
        {"UXTHEME.DLL", "DrawThemeParentBackground", 3},
        {"UXTHEME.DLL", "OpenThemeData", 2},
        {"UXTHEME.DLL", "DrawThemeBackground", 6},
        {"UXTHEME.DLL", "GetThemeTextExtent", 9},
        {"UXTHEME.DLL", "DrawThemeText", 9},
        {"UXTHEME.DLL", "CloseThemeData", 1},
        {"UXTHEME.DLL", "SetWindowTheme", 3},
        {"UXTHEME.DLL", "GetThemeBackgroundRegion", 6},
        {"UXTHEME.DLL", "DrawThemeBackgroundEx", 6, 47},
        {"UXTHEME.DLL", "GetThemeMargins", 7},
        {"UXTHEME.DLL", "GetThemeColor", 5},
        {"UXTHEME.DLL", "GetThemeFont", 6},
        {"UXTHEME.DLL", "GetThemeRect", 5},
        {"UXTHEME.DLL", "IsAppThemed", 0},
    };
    for (const auto &e : extensions)
        if (Same(dll, e.dll) && (name ? !e.ordinal && !strcmp(e.name, name) : e.ordinal && ordinal == e.ordinal)) {
            if (const unsigned found = FindImport("NEOXP.EXPLORER", e.name)) return GateBase + 16 * (found - 1);
            return NewImport("NEOXP.EXPLORER", e.name, e.argc);
        }
    return 0;
}

// If the installed symbol font is unavailable, preserve XP's 11px
// toolbar dropdown ('6') and submenu ('8') in one small raster strike.
// Both CreateFontW and CreateFontIndirectW request this face.
static unsigned XpMenuArrows()
{
    constexpr unsigned table = 118, bits = table + 5*4, right = bits + 11, face = right + 22;
    unsigned char font[face + 8] = {};
    auto word = [&](unsigned off, unsigned x) {
        font[off] = x & 255;
        font[off+1] = x >> 8;
    };
    word(0,0x200); word(2,sizeof font);
    word(0x44,8); word(0x46,96); word(0x48,96);
    word(0x4a,11); word(0x53,400); font[0x55] = 2;
    word(0x58,11); font[0x5a] = 0x31;
    word(0x5b,5); word(0x5d,11);
    font[0x5f] = '5'; font[0x60] = '8';
    word(0x63,2); word(0x69,face); word(0x71,bits);
    word(table+2,bits); word(table+4,5); word(table+6,bits);
    word(table+10,right); word(table+12,11); word(table+14,right); word(table+18,face);
    font[bits+4] = 0xf8;
    font[bits+5] = 0x70;
    font[bits+6] = 0x20;
    for (unsigned i=0; i<4; ++i)
        font[right+2+i] = font[right+8-i] = (0x0f << (3-i)) & 0x0f;
    memcpy(font+face,"Marlett",8);
    return Gdi::CreateFontMemory(font,sizeof font);
}

unsigned Application::XpExplorerApi(ApiName name, const unsigned *a)
{
    auto startPlace = [&](unsigned entry) {
        if (!modules[0].pe) return XpStart::Place{};
        return XpStart::Resolve(entry, modules[0].handle, modules[0].pe->SizeOfImage(),
            [&](unsigned p, void *out, unsigned size) { return Read(p, out, size); });
    };
    switch (name.id) {
#include "x86_xp_boot.inc"
#include "x86_xp_transfer.inc"
#include "x86_xp_taskband.inc"
#include "x86_xp_session.inc"
#include "x86_xp_start_dialog.inc"
#include "x86_xp_link.inc"
#include "x86_xp_variant.inc"
#include "x86_xp_persist.inc"
#include "x86_xp_start_panel.inc"
#include "x86_xp_start_objects.inc"
    API_CASE("CreateEventW") {
        unsigned value = 0;
        if (!XpUnicodeApi(name, a, value)) return 0;
        // No separate NT Service Control Manager boots in this host. The
        // process starts after the guest's built-in providers are ready.
        constexpr char16_t ready[] = u"Global\\ScmCreatedEvent";
        char16_t text[sizeof ready / 2] = {};
        if (value && a[3] && virtual_memory.Access(a[3], sizeof text, false) &&
            Read(a[3], text, sizeof text) && !memcmp(text, ready, sizeof text))
            ThreadApi("SetEvent", &value);
        return value;
    }
    API_CASE("SHAreIconsEqual") return a[0] == a[1];
    API_CASE("SHTestTokenPrivilegeW") {
        // The local shell can end the guest session via ExitWindowsEx.
        // No privilege adjustment or host shutdown is involved.
        constexpr char16_t shutdown[] = u"SeShutdownPrivilege";
        char16_t text[sizeof shutdown/2];
        return !a[0] && a[1] && virtual_memory.Access(a[1],sizeof text,false) &&
               Read(a[1],text,sizeof text) && !memcmp(text,shutdown,sizeof text);
    }
    API_CASE("SHLWAPI_563")
    API_CASE("SHTestTokenMembership")
    API_CASE("DisconnectWindowsDialog")
        return 0;
#include "x86_xp_theme.inc"
    API_CASE("GetSystemWindowsDirectoryW") {
        constexpr char16_t path[] = u"C:\\WINDOWS";
        if (a[1] < sizeof path / 2) return sizeof path / 2;
        return Store(a[0], path, sizeof path) ? sizeof path / 2 - 1 : 0;
    }
    API_CASE("GetModuleHandleExW") {
        if (!a[2] || !virtual_memory.Access(a[2], 4, true)) {
            last_error = 87;
            return 0;
        }
        Write32(a[2], 0);
        unsigned index = 0;
        if (a[0] & 4) {
            for (; index < module_watermark; ++index) {
                auto &m = modules[index];
                if (m.kind && m.pe && a[1] >= m.handle && a[1] - m.handle < m.pe->SizeOfImage()) break;
            }
        } else if (a[1]) {
            char path[260] = {};
            for (unsigned i = 0; i < 259; ++i) {
                unsigned short c = 0;
                if (!Read(a[1] + 2 * i, &c, 2)) return 0;
                if (!c) break;
                path[i] = char(AnsiNarrow(c));
            }
            index = FindModule(path);
        }
        if (index >= module_watermark || !modules[index].kind) {
            last_error = 126;
            return 0;
        }
        if (!(a[0] & 2) && index) ++modules[index].references;
        Write32(a[2], modules[index].handle);
        return 1;
    }
    API_CASE("SHCreateSessionKey") {
        const auto path = String("Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\SessionInfo\\0");
        if (!path) return 0x8007000e;
        const unsigned params[] = {0x80000001u, path, 0, 0, 1, a[0], 0, a[1], 0};
        const unsigned err = RegistryApi("RegCreateKeyExA", params);
        Free(path);
        return err ? 0x80070000u | err : 0;
    }
    API_CASE("EnumPrintersW") {
        const unsigned empty = 0;
        if (!a[5] || !a[6] || !virtual_memory.Access(a[5],4,true) || !virtual_memory.Access(a[6],4,true) ||
            !Store(a[5],&empty,4) || !Store(a[6],&empty,4)) { last_error = 87; return 0; }
        last_error = 1062;
        return 0;
    }
    API_CASE("OpenPrinterW") {
        if (!a[1] || !virtual_memory.Access(a[1],4,true)) { last_error = 87; return 0; }
        Write32(a[1],0);
        last_error = 1062;
        return 0;
    }
    API_CASE("ClosePrinter")
        last_error = 6; // ERROR_INVALID_HANDLE
        return 0;
    API_CASE("RegisterPrintNotify")
        // The standalone machine has no spooler or live printer queues.
        // XP's shell folder can still enumerate its PrintHood shortcuts.
        last_error = 1062; // ERROR_SERVICE_NOT_ACTIVE
        return 0;
    API_CASE("ApphelpCheckExe") {
        // SHELL32 asks the compatibility provider before loading each CPL
        // into Explorer. Only permit the applets supported by this profile.
        char path[260]{};
        for (unsigned i=0; i<sizeof path; ++i) {
            char16_t c = 0;
            if (!a[0] || a[0] > ~0u - 2*i - 1 || !virtual_memory.Access(a[0]+2*i,2,false) ||
                !Read(a[0]+2*i,&c,2) || c>127) return 0;
            if (!c) {
                unsigned node = 0;
                const bool known = !strcasecmp(path,"C:\\WINDOWS\\system32\\sysdm.cpl") ||
                    (XpRuntime::standalone && !strcasecmp(path,XpCompat::TimeDate)) ||
                    (XpRuntime::standalone && !strcasecmp(path,XpCompat::AppWiz)) ||
                    (XpDisplay::available && !strcasecmp(path,XpDisplay::panel));
                return known && !files.store.Lookup(path,node) && !(files.store.Get(node)->attributes & 16);
            }
            path[i] = char(c);
        }
        return 0;
    }
    API_CASE("XPQueryLogonUI") {
        // XP SHELL32 queries MSGINA before choosing the session dialog.
        // This profile has no Winlogon or fast user switching service.
        if (!a[0] || !a[1] || !virtual_memory.Access(a[0],4,true) ||
            !virtual_memory.Access(a[1],4,true)) return 0x80004003u;
        Write32(a[0],0);
        Write32(a[1],0);
        return 0x80004002u; // no logon UI provider, use the shell dialog
    }
    API_CASE("DelayLoadFailureHook") {
        if (!a[0]) return 0;
        if (a[1] <= 65535) {
            if (XpRuntime::standalone && Same(ReadString(a[0]),"MSGINA.DLL"))
                return XpExplorerImport("MSGINA.DLL",nullptr,a[1]);
            return 0;
        }
        const char *library = ReadString(a[0]);
        if (XpRuntime::standalone && (Same(library,"OLE32.DLL") || Same(library,"MPR.DLL") ||
            Same(library,"NETAPI32.DLL") || Same(library,"UXTHEME.DLL") ||
            Same(library,"SETUPAPI.DLL") || Same(library,"APPHELP.DLL") || Same(library,"OLEAUT32.DLL") ||
            Same(library,"PRINTUI.DLL") || Same(library,"WINSPOOL.DRV") ||
            Same(library,"SHDOCVW.DLL") || Same(library,"BROWSEUI.DLL"))) {
            char target[64]; snprintf(target,sizeof target,"%s",library);
            return XpExplorerImport(target,ReadString(a[1]),0);
        }
        if (Same(library, "USERENV.DLL"))
            return XpExplorerImport("USERENV.DLL", ReadString(a[1]), 0);
        if (Same(library, "WINSTA.DLL"))
            return XpExplorerImport("WINSTA.DLL", ReadString(a[1]), 0);
        return 0;
    }
    API_CASE("GetProfileType") {
        // The imported profile is local and persists across launches.
        constexpr unsigned local = 0;
        if (!a[0] || !Store(a[0], &local, sizeof local)) { last_error = 87; return 0; }
        return 1;
    }
    API_CASE("SHParseDisplayName") {
        if (!a[0] || !virtual_memory.Access(a[0], 2, false) || !a[2] || !virtual_memory.Access(a[2], 4, true) ||
            (a[4] && !virtual_memory.Access(a[4], 4, true))) return 0x80070057u;
        Write32(a[2], 0);
        // Delegate namespace parsing and PIDL ownership to the existing
        // desktop folder, preserving the caller's bind context.
        const unsigned get = ModuleProcedure(FindModule("SHELL32.DLL"), "SHGetDesktopFolder", 0);
        if (!get) return 0x80004001u;
        const unsigned mem = Allocate(12);
        if (!mem) return 0x8007000eu;
        unsigned status = Call(get, &mem, 1);
        if (!status) {
            const unsigned desktop = Read32(mem);
            const unsigned table = desktop && virtual_memory.Access(desktop,4,false) ? Read32(desktop) : 0;
            if (!table || !virtual_memory.Access(table,16,false) || !Read32(table+8) || !Read32(table+12)) {
                Free(mem);
                return 0x80004002u;
            }
            Write32(mem + 4, 0);
            Write32(mem + 8, a[3]);
            const unsigned args[] = {desktop, 0, a[1], a[0], mem + 4, a[2], mem + 8};
            status = Call(Read32(table + 12), args, 7);
            if (!status && a[4]) Write32(a[4], Read32(mem + 8));
            Call(Read32(table + 8), &desktop, 1);
        }
        Free(mem);
        return status;
    }
    API_CASE("NtQueryInformationProcess") return 0xc0000003u;
    API_CASE("SHMapIDListToImageListIndexAsync") {
        // The older shell exports the synchronous form. Returning S_OK and
        // both indices tells XP Explorer that no completion callback is due.
        if (!a[1] || !a[2] || !a[7] || !virtual_memory.Access(a[7], 4, true) ||
            (a[8] && !virtual_memory.Access(a[8], 4, true))) return 0x80070057u;
        const unsigned proc = ModuleProcedure(FindModule("SHELL32.DLL"), nullptr, 77);
        if (!proc) return 0x80004001u;
        unsigned args[] = {a[1], a[2], a[8]};
        const unsigned icon = Call(proc, args, 3);
        Write32(a[7], icon);
        return icon == ~0u ? 0x80004005u : 0;
    }
    API_CASE("IUnknown_TranslateAcceleratorIO")
    API_CASE("IUnknown_UIActivateIO")
    API_CASE("IUnknown_OnFocusChangeIS")
    API_CASE("IStream_ReadPidl")
    API_CASE("IStream_WritePidl")
    API_CASE("UEMRegisterNotify")
    API_CASE("SHParseDarwinIDFromCacheW")
    API_CASE("SHRegisterDarwinLink")
    API_CASE("SHReValidateDarwinCache")
    API_CASE("SHCreateThreadRef")
    API_CASE("SHLimitInputEdit")
    API_CASE("SHGetImageList")
        return 0x80004001;
    API_CASE("CheckDiskSpace")
    API_CASE("CheckStagingArea")
    API_CASE("AllowSetForegroundWindow")
    API_CASE("LockSetForegroundWindow")
    API_CASE("IsHungAppWindow")
    API_CASE("PrintWindow")
    API_CASE("CreateJobObjectW")
    API_CASE("UnregisterWait")
    API_CASE("AssignProcessToJobObject")
    API_CASE("WinStationRegisterConsoleNotification")
    API_CASE("WinStationUnRegisterConsoleNotification")
    API_CASE("WinStationSetInformationW")
    API_CASE("SetInformationJobObject")
    API_CASE("ActivateActCtx")
    API_CASE("DeactivateActCtx")
    API_CASE("RegisterWaitForSingleObject")
        last_error = 120;
        return 0;
    default:
        return 0x80070006u;
    }
}
}
