// SPDX-License-Identifier: GPL-2.0-or-later
// NT services imported by the installed XP helpers and System Properties.
// The caller filter is in Resolve. Do not change the 9x export tables.
#include "xp_nt_version.h"
#include "xp_about.h"
#include "xp_display.h"
#include "xp_font_sizes.h"
#include "xp_luna_sizes.h"
#include "gdi_alpha.h"
#include "xp_luna_draw.h"
#include "user_settings.h"
namespace X86
{
unsigned Application::XpNtImport(const char *dll, const char *name, unsigned ordinal)
{
    struct Entry {
        const char *dll, *name;
        unsigned argc, ordinal = 0;
    };
    static constexpr Entry display[] = {
        {"SETUPAPI.DLL", "SetupOpenInfFileW", 4},
        {"SETUPAPI.DLL", "SetupCloseInfFile", 1},
        {"SETUPAPI.DLL", "SetupFindFirstLineW", 4},
        {"SETUPAPI.DLL", "SetupFindNextLine", 2},
        {"SETUPAPI.DLL", "SetupGetStringFieldW", 5},
        {"SETUPAPI.DLL", "SetupGetIntField", 3},
        {"SYSSETUP.DLL", "SetupChangeFontSize", 2},
        {"KERNEL32.DLL", "ProcessIdToSessionId", 2},
        {"KERNEL32.DLL", "GetSystemDefaultUILanguage", 0},
        {"KERNEL32.DLL", "DelayLoadFailureHook", 2},
        {"UXTHEME.DLL", "IsThemeActive", 0},
        {"UXTHEME.DLL", "GetCurrentThemeName", 6},
        {"UXTHEME.DLL", "QueryThemeServices", 0, 1},
        {"MSGINA.DLL", "IsWelcomeScreenEnabled", 0, 13},
        {"USER32.DLL", "EnumDisplayDevicesW", 4},
        {"USER32.DLL", "DrawCaptionTempW", 7},
        {"USER32.DLL", "SendDlgItemMessageW", 5},
        {"SHELL32.DLL", "SHCreatePropSheetExtArrayW", 3, 168},
        {"SHELL32.DLL", "SHGetFolderPathW", 5},
        {"KERNEL32.DLL", "GetProcAddress", 2},
        {"COMCTL32.DLL", "PropertySheetW", 1},
        {"NEOXP.NT", "XpSheetCallback", 3},
        {"NEOXP.NT", "XpSheetSubclass", 6},
        {"NEOXP.NT", "XpDesktopPage", 2},
        {"USER32.DLL", "EnumDisplaySettingsExW", 4},
        {"USER32.DLL", "ChangeDisplaySettingsW", 2},
        {"USER32.DLL", "ChangeDisplaySettingsExW", 5},
        {"SHLWAPI.DLL", "SHLoadIndirectString", 4, 487},
        {"SHLWAPI.DLL", "SHPropertyBag_ReadStr", 4, 494},
        {"SHLWAPI.DLL", "SHPropertyBag_WriteStr", 3, 495},
        {"SHLWAPI.DLL", "SHPropertyBag_ReadLong", 3, 496},
        {"SHLWAPI.DLL", "SHPropertyBag_WriteLong", 3, 497},
        {"SHLWAPI.DLL", "SHPropertyBag_WriteBOOL", 3, 499},
        {"SHLWAPI.DLL", "SHPropertyBag_ReadDWORD", 3, 507},
        {"SHLWAPI.DLL", "SHPropertyBag_WriteDWORD", 3, 508},
        {"SHLWAPI.DLL", "SHPropertyBag_ReadBOOL", 3, 534},
        {"UXTHEME.DLL", "ThemeSystemParametersInfoW", 4, 45},
        {"UXTHEME.DLL", "ThemeGetSystemMetrics", 1, 43},
        {"UXTHEME.DLL", "EnumThemeColors", 4, 9},
        {"UXTHEME.DLL", "EnumThemeSizes", 4, 10},
        {"UXTHEME.DLL", "GetThemeDefaults", 5, 7},
        {"UXTHEME.DLL", "EnumThemes", 3, 8},
        {"UXTHEME.DLL", "DrawThemePreview", 8, 13},
        {"UXTHEME.DLL", "OpenThemeFile", 5, 2},
        {"UXTHEME.DLL", "CloseThemeFile", 1, 3},
        {"UXTHEME.DLL", "ThemeFileInfo", 2, 14},
        {"UXTHEME.DLL", "OpenThemeDataFromFile", 4, 16},
        {"UXTHEME.DLL", "CloseThemeData", 1},
        {"UXTHEME.DLL", "ThemeMetricFromFile", 2, 18},
        {"UXTHEME.DLL", "ThemeFontFromFile", 3, 19},
        {"UXTHEME.DLL", "ThemeApplyOptions", 1, 29},
        {"UXTHEME.DLL", "GetThemeParseErrorInfo", 1, 48},
        {"UXTHEME.DLL", "SetSystemVisualStyle", 4, 65},
        {"UXTHEME.DLL", "GetThemeSysColor", 2},
        {"UXTHEME.DLL", "GetThemeSysString", 4},
        {"UXTHEME.DLL", "GetThemeSysBool", 2},
        {"UXTHEME.DLL", "GetThemeDocumentationProperty", 4},
        {"SECUR32.DLL", "GetUserNameExW", 3},
    };
    static constexpr Entry entries[] = {
        {"ADVAPI32.DLL", "RegOpenCurrentUser", 2},
        {"WINSPOOL.DRV","OpenPrinterW",3}, {"WINSPOOL.DRV","ClosePrinter",1},
        {"WINSPOOL.DRV","GetPrinterDriverW",6}, {"COMCTL32.DLL","CreateStatusWindowW",4},
        {"SHELL32.DLL","ShellAboutW",4}, {"SHELL32.DLL","DragFinish",1},
        {"USER32.DLL","WinHelpW",4},
        {"SHELL32.DLL","DragQueryFileW",4}, {"COMDLG32.DLL","ChooseFontW",1},
        {"COMDLG32.DLL","PrintDlgExW",1}, {"COMDLG32.DLL","PageSetupDlgW",1},
        {"KERNEL32.DLL", "CreateActCtxW", 1},
        {"KERNEL32.DLL", "ActivateActCtx", 2},
        {"KERNEL32.DLL", "DeactivateActCtx", 2},
        {"KERNEL32.DLL", "ReleaseActCtx", 1},
        {"IMM32.DLL", "ImmDisableIME", 1},
        {"IMAGEHLP.DLL", "ImageDirectoryEntryToData", 4},
        {"SHELL32.DLL", "ShellExecuteExW", 1},
        {"NTDLL.DLL", "RtlGetNtVersionNumbers", 3},
        {"NTDLL.DLL", "RtlFreeUnicodeString", 1},
        {"NTDLL.DLL", "RtlFreeHeap", 3},
        {"NTDLL.DLL", "RtlInitUnicodeString", 2},
        {"NTDLL.DLL", "RtlInitUnicodeStringEx", 2},
        {"NTDLL.DLL", "RtlDosPathNameToNtPathName_U", 4},
        {"NTDLL.DLL", "NtOpenFile", 6},
        {"NTDLL.DLL", "NtCreateFile", 11},
        {"NTDLL.DLL", "NtQueryInformationFile", 5},
        {"NTDLL.DLL", "NtSetInformationFile", 5},
        {"NTDLL.DLL", "NtFsControlFile", 10},
        {"NTDLL.DLL", "RtlCopySid", 3},
        {"NTDLL.DLL", "NtQueryInformationToken", 5},
        {"NTDLL.DLL", "RtlConvertSidToUnicodeString", 3},
        {"NTDLL.DLL", "RtlAdjustPrivilege", 4},
        {"NTDLL.DLL", "RtlGetNtProductType", 1},
        {"NTDLL.DLL", "NtQuerySystemInformation", 4},
        {"NTDLL.DLL", "NtCreatePagingFile", 4},
        {"NTDLL.DLL", "RtlGetSetBootStatusData", 6},
        {"NTDLL.DLL", "RtlLockBootStatusData", 1},
        {"NTDLL.DLL", "RtlUnlockBootStatusData", 1},
        {"NTDLL.DLL", "NtSetSystemInformation", 3},
        {"NTDLL.DLL", "NtClose", 1},
        {"NTDLL.DLL", "NtQuerySymbolicLinkObject", 3},
        {"NTDLL.DLL", "NtOpenSymbolicLinkObject", 3},
        {"NTDLL.DLL", "RtlLengthSid", 1},
        {"KERNEL32.DLL", "GlobalMemoryStatusEx", 1},
        {"KERNEL32.DLL", "VerifyVersionInfoW", 4},
        {"USER32.DLL", "wsprintfW", 0x80000002u},
        {"USER32.DLL", "wvsprintfW", 3},
        {"ADVAPI32.DLL", "CheckTokenMembership", 3},
        {"SHELL32.DLL", "RestartDialogEx", 4, 730},
        {"SHLWAPI.DLL", "IsOS", 1, 437},
        {"SETUPAPI.DLL", "pSetupDoesUserHavePrivilege", 1},
        {"SETUPAPI.DLL", "pSetupIsUserAdmin", 0},
        {"USERENV.DLL", "DeleteProfileW", 3},
        {"USERENV.DLL", "UserEnv124", 5, 124},
        // NETID imports these even when it opens in read-only mode.
        {"KERNEL32.DLL", "GetComputerNameExW", 3},
        {"KERNEL32.DLL", "SetComputerNameExW", 2},
        {"KERNEL32.DLL", "DnsHostnameToComputerNameW", 3},
        {"KERNEL32.DLL", "GetSystemWindowsDirectoryW", 2},
        {"NETAPI32.DLL", "I_NetNameValidate", 4},
        {"NETAPI32.DLL", "I_NetPathType", 4},
        {"NETAPI32.DLL", "DsGetDcNameW", 6},
        {"NETAPI32.DLL", "NetUnjoinDomain", 4},
        {"NETAPI32.DLL", "NetJoinDomain", 6},
        {"NETAPI32.DLL", "NetRenameMachineInDomain", 5},
        {"NETAPI32.DLL", "NetValidateName", 5},
        {"NETAPI32.DLL", "NetWkstaGetInfo", 3},
        {"NETAPI32.DLL", "NetServerGetInfo", 3},
        {"NETAPI32.DLL", "NetServerSetInfo", 4},
        {"NETAPI32.DLL", "NetApiBufferFree", 1},
        {"NETAPI32.DLL", "DsRoleFreeMemory", 1},
        {"NETAPI32.DLL", "DsRoleGetPrimaryDomainInformation", 3},
        {"DNSAPI.DLL", "DnsQueryConfig", 6},
        {"DNSAPI.DLL", "DnsNameCompareEx_W", 3},
        {"DNSAPI.DLL", "DnsValidateName_W", 2},
        {"DNSAPI.DLL", "DnsRecordListFree", 2},
        {"DNSAPI.DLL", "DnsQuery_W", 6},
        {"DNSAPI.DLL", "DnsStatusString", 4},
        {"CREDUI.DLL", "CredUIPromptForCredentialsW", 10},
    };
    auto lookup = [&](const auto &entries) {
        for (const auto &entry : entries)
            if (Same(dll, entry.dll) && (name ? !strcmp(entry.name, name) : entry.ordinal && entry.ordinal == ordinal)) {
                if (const unsigned found = FindImport("NEOXP.NT", entry.name)) return GateBase + 16 * (found - 1);
                return NewImport("NEOXP.NT", entry.name, entry.argc);
            }
        return 0u;
    };
    if (XpDisplay::available && Same(modules[0].path,XpCompat::Rundll) &&
        FindModule(XpDisplay::panel) != ModuleCapacity) {
        static constexpr Entry graphics[] = {{"MSIMG32.DLL","TransparentBlt",11}};
        if (XpRuntime::standalone && Same(dll,"MSIMG32.DLL")) return lookup(graphics);
        if (unsigned result = lookup(display)) return result;
    }
    if (XpRuntime::standalone && FindModule(XpCompat::TimeDate) != ModuleCapacity) {
        static constexpr Entry clock[] = {
            {"IMM32.DLL","ImmAssociateContext",2},
            {"NTDLL.DLL","_chkstk",0},
            {"NTDLL.DLL","_vsnwprintf",0x80000004u},
            {"NTDLL.DLL","NtOpenProcessToken",3},
            {"NTDLL.DLL","NtAdjustPrivilegesToken",6},
        };
        if (unsigned result = lookup(clock)) return result;
    }
    return lookup(entries);
}

unsigned Application::XpNtApi(ApiName name, const unsigned *a)
{
    struct ModalSheet {
        Application *app;
        unsigned callback;
        ModalSheet *previous;
        bool restart = false;
        bool theme_changed = false;
        unsigned background = 0;
        std::vector<XpDisplay::FontSize> fonts{};
    };
    static thread_local ModalSheet *sheet = nullptr;
    constexpr unsigned clockToken = 0x71000013; // guest TIMEDATE.CPL only
    constexpr unsigned NotImplemented = 0xc0000002u, BadAddress = 0xc0000005u, InvalidSid = 0xc0000078u;
    auto read = [&](unsigned address, void *data, unsigned size) {
        return address && virtual_memory.Access(address, size, false) && Read(address, data, size);
    };
    auto write = [&](unsigned address, const void *data, unsigned size) {
        return address && virtual_memory.Access(address, size, true) && Store(address, data, size);
    };
    auto matches = [&](unsigned ptr, const auto &text) {
        char16_t buf[sizeof text/2] = {};
        if (!read(ptr,buf,sizeof buf)) return false;
        auto upper = [](char16_t ch) { return ch >= 'a' && ch <= 'z' ? ch-32 : int(ch); };
        for (unsigned i=0; i<sizeof text/2; ++i) if (upper(buf[i]) != upper(text[i])) return false;
        return true;
    };
    auto lunaSize = [&](unsigned path) {
        if (!path || matches(path,u"NormalSize")) return 0u;
        if (XpRuntime::standalone && matches(path,u"LargeFonts")) return 1u;
        if (XpRuntime::standalone && matches(path,u"ExtraLargeFonts")) return 2u;
        return ~0u;
    };
    struct UnicodeString {
        unsigned short length, maximum;
        unsigned buffer;
    };
    auto readName = [&](const char *path, const char *field, unsigned short *out, unsigned capacity) {
        auto &store = Registry::System();
        const Registry::Value *v = nullptr;
        unsigned key = 0;
        bool created = false;
        if (store.Open(store.roots[2], path, false, key, created) || store.Query(key, field, v) ||
            !v || v->type != 1 || !v->data || !v->size || v->size > capacity) return 0u;
        unsigned n = 0;
        for (; n < v->size && v->data[n]; ++n) {
            if (n + 1 >= capacity) return 0u;
            out[n] = AnsiWide(v->data[n]);
        }
        out[n] = 0;
        return n;
    };
    switch (name.id) {
    API_CASE("RtlGetNtVersionNumbers") {
        // MSVCRT on XP asks for three optional DWORDs, including the
        // build type bits of the installed retail NT runtime.
        const auto &v = XpNt::version;
        const unsigned fields[] = {v.major, v.minor, v.build | 0xf0000000u};
        for (unsigned i=0; i<3; ++i)
            if (a[i] && !write(a[i],fields+i,4)) last_error = 998;
        return 0;
    }
    API_CASE("ProcessIdToSessionId") {
        if(a[0]!=process_id) { last_error=87;return 0; }
        const unsigned session=0;
        return write(a[1],&session,4);
    }
    API_CASE("GetSystemDefaultUILanguage") return DefaultLocaleApi("GetSystemDefaultLangID");
    API_CASE("DelayLoadFailureHook") {
        if (!a[0] || !a[1]) return 0;
        char dll[260] = {};
        snprintf(dll,sizeof dll,"%s",ReadString(a[0]));
        if (Same(dll,"UXTHEME.DLL") || Same(dll,"MSGINA.DLL") ||
            (XpRuntime::standalone && (Same(dll,"SETUPAPI.DLL") || Same(dll,"SYSSETUP.DLL")))) {
            const char *function = a[1] <= 0xffff ? nullptr : ReadString(a[1]);
            const unsigned ordinal = function ? 0 : a[1];
            unsigned address = XpNtImport(dll,function,ordinal);
            if (!address) address = XpExplorerImport(dll,function,ordinal);
            return address;
        }
        return XpExplorerApi(name,a);
    }
    API_CASE("IsThemeActive") return XpLuna::enabled;
    // No guest logon screen or fast user switching in the native host.
    API_CASE("IsWelcomeScreenEnabled") return 0;
    API_CASE("QueryThemeServices") return XpDisplay::luna ? 1 : 0;
#include "x86_xp_gradient.inc"
    API_CASE("GdiAlphaBlend") {
        if (!Gdi::AlphaBlend(a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7],a[8],a[9],a[10]&~0x8000u)) {
            last_error=87;
            return 0;
        }
        User::DrawingChanged(a[0]);
        return 1;
    }
#include "x86_xp_display.inc"
#include "x86_xp_fonts.inc"
    API_CASE("ThemeSystemParametersInfoW") {
        if (a[0] == 14 || a[0] == 16 || a[0] == 83 || a[0] == 84)
            return Api("SystemParametersInfoA",a);
        unsigned value = 0;
        if (XpUnicodeApi("SystemParametersInfoW",a,value)) return value;
        last_error = 120; return 0;
    }
    API_CASE("ThemeGetSystemMetrics") return Api("GetSystemMetrics",a);
    API_CASE("GetUserNameExW") last_error=120;return 0;
    API_CASE("RegOpenCurrentUser") {
        // The guest has one local profile. Open its existing HKCU with the
        // supplied access mask and validate the caller's output as usual.
        const unsigned open[16] = {0x80000001u, 0, 0, a[0], a[1]};
        return Api("RegOpenKeyExA", open);
    }
    API_CASE("OpenPrinterW") API_CASE("ClosePrinter") API_CASE("GetPrinterDriverW")
    API_CASE("DragFinish")
    API_CASE("DragQueryFileW") API_CASE("ChooseFontW") API_CASE("PageSetupDlgW")
        last_error = 120; return 0;
    API_CASE("PrintDlgExW") return 0x80004001u;
    API_CASE("WinHelpW") {
        // HELP_QUIT takes no help filename or data. The existing viewer
        // path also succeeds when there is no help session to close.
        if (a[2] != 2) { last_error = 120; return 0; }
        const unsigned quit[] = {a[0], 0, 2, 0};
        return WinHelpApi(quit);
    }
    API_CASE("ShellAboutW") {
        if (!XpCompat::Notepad(modules[0].path)) { last_error = 120; return 0; }
        if (a[0] && !User::IsWindow(a[0])) { last_error = 1400; return 0; }
        // Both profiles use the resources in the installed NT shell.
        // Map it as data only, without binding or executing that DLL.
        const unsigned view = LoadDatafileModule("C:\\WINDOWS\\system32\\shell32.dll");
        if (!view) return 0;
        ResourceModule shell;
        unsigned length = 0, bytes = 0;
        const auto *data = ResolveResourceModule(view, shell)
            ? shell.pe->Resource(5, XpAbout::Dialog, &length) : nullptr;
        if (!data || !length || length > 65536) {
            FreeDatafileModule(view); last_error = 1812; return 0;
        }
        const auto *dib = shell.pe->Resource(2, XpAbout::Banner, &bytes);
        const unsigned banner = XpAbout::ValidBanner(dib, bytes) ? CreateResourceBitmap(dib, bytes) : 0;
        const unsigned focus = User::GetFocus();
        const unsigned hwnd = CreateDialogTemplate(data, length, a[0], XpAbout::Procedure, a[1], true);
        FreeDatafileModule(view);
        if (!hwnd) {
            if (banner) Api("DeleteObject", &banner);
            return 0;
        }
        if (auto *dialog = FindDialog(hwnd)) dialog->previous_focus = focus;
        if (banner) Send(User::GetDlgItem(hwnd, XpAbout::BannerControl), 0x172, 0, banner);
        if (a[3]) Send(User::GetDlgItem(hwnd, XpAbout::IconControl), 0x170, a[3], 0);
        const unsigned result = RunModal(hwnd);
        if (banner) Api("DeleteObject", &banner);
        return result != ~0u;
    }
    API_CASE("CreateStatusWindowW") {
        char text[1024];
        for (unsigned i=0; i<sizeof text; ++i) {
            unsigned short c=0;
            if (a[1] && !read(a[1]+2*i,&c,2)) return 0;
            text[i] = char(AnsiNarrow(c));
            if (!c) {
                const unsigned string = String(text);
                if (!string) return 0;
                const unsigned args[] = {a[0],string,a[2],a[3]};
                const unsigned result = CommonControlApi(6,args);
                Free(string);
                return result;
            }
        }
        last_error=87; return 0;
    }
    // No side-by-side activation or IME provider. Let RUNDLL32 and
    // CONTROL choose their own fallbacks for these optional facilities.
    API_CASE("CreateActCtxW") last_error = 120; return ~0u;
    API_CASE("ActivateActCtx")
    API_CASE("DeactivateActCtx")
    API_CASE("ReleaseActCtx")
    API_CASE("ImmDisableIME") last_error = 120; return 0;
    API_CASE("ImmAssociateContext") return 0; // No guest input context.
    API_CASE("_vsnwprintf") return CrtOutputApi("_vsnwprintf",a);
    API_CASE("_chkstk") {
        // i386 _chkstk receives the frame size in EAX and returns with
        // ESP below the reserved frame. Guest stack pages are pre-mapped.
        const unsigned sp = Register(Reg::Esp), bytes = Register(Reg::Eax);
        unsigned ip = 0, stack[2] = {};
        if (!read(Teb()+4,stack,sizeof stack) || sp > ~4u || sp+4 > stack[0] || sp < stack[1] ||
            bytes > sp+4-stack[1] || !read(sp,&ip,4) ||
            (bytes && !virtual_memory.Access(sp+4-bytes,bytes,true))) {
            Fail("Guest stack exhausted in _chkstk");
            return 0;
        }
        auto &thread = threads[current_thread];
        thread.context_redirect = 1;
        thread.redirect_eip = ip;
        thread.redirect_esp = sp+4-bytes;
        return bytes;
    }
    API_CASE("NtOpenProcessToken") {
        // Only TIMEDATE.CPL asks about this process's virtual clock. The
        // clock APIs use the offset of this guest profile (x86_time.cpp).
        if (a[0] != ~0u || a[1] != 0x28) return 0xc0000022u;
        return write(a[2],&clockToken,4) ? 0 : BadAddress;
    }
    API_CASE("NtAdjustPrivilegesToken") {
        if (a[0] != clockToken) return 0xc0000008u;
        unsigned requested[4] = {};
        if (!read(a[2],requested,sizeof requested)) return BadAddress;
        if (a[1] || requested[0] != 1 || requested[1] != 12 ||
            requested[2] || (requested[3] & ~2u)) return 0xc0000061u;
        constexpr unsigned previous[] = {1,12,0,0};
        constexpr unsigned bytes = sizeof previous;
        if (a[5] && !write(a[5],&bytes,4)) return BadAddress;
        if (a[4] && a[3] < bytes) return 0xc0000023u;
        if (a[4] && !write(a[4],previous,bytes)) return BadAddress;
        return 0;
    }
    API_CASE("ImageDirectoryEntryToData") {
        // RUNDLL32 inspects the load configuration of a mapped PE32.
        // Its optional query can have a null base. The 9x IMAGEHLP
        // dereferences that base before checking the PE signature.
        const auto index = ModuleIndex(a[0]);
        if (index >= ModuleCapacity || !a[1] || a[2] >= 16 || !a[3]) return 0;
        auto *pe = modules[index].pe;
        if (!pe || pe->Arm64() || pe->Base() != a[0]) return 0;
        const auto headers = pe->SizeOfHeaders();
        unsigned offset = 0, count = 0, entry[2] = {};
        if (headers < 64 || !read(a[0] + 60, &offset, 4) || offset > headers ||
            headers - offset < 128 + 8 * a[2] ||
            !read(a[0] + offset + 116, &count, 4) || a[2] >= count ||
            !read(a[0] + offset + 120 + 8 * a[2], entry, sizeof entry) ||
            !entry[0] || entry[0] >= pe->SizeOfImage() || entry[1] > pe->SizeOfImage() - entry[0] ||
            !write(a[3], &entry[1], 4)) return 0;
        return a[0] + entry[0];
    }
    API_CASE("ShellExecuteExW") {
        // CONTROL supplies a Unicode SHELLEXECUTEINFO, requesting a wait
        // for the child to become input-idle. The shell execution provider
        // already owns command resolution, errors and process creation.
        unsigned info[15] = {};
        if (!read(a[0], info, sizeof info) || !virtual_memory.Access(a[0], sizeof info, true) ||
            info[0] != sizeof info) { last_error = 87; return 0; }
        const unsigned flags = info[1];
        constexpr unsigned Wait = 0x02000000, Unicode = 0x100, Keep = 0x40;
        info[1] &= ~(Wait | Unicode);
        if (flags & Wait) info[1] |= Keep;
        std::string strings;
        for (unsigned slot : {3u,4u,5u,6u,10u}) {
            if (!info[slot] || (slot == 10 && (flags & 3) != 1)) continue;
            const unsigned source = info[slot];
            info[slot] = sizeof info + unsigned(strings.size());
            std::string text;
            for (unsigned i = 0;; i += 2) {
                unsigned short ch = 0;
                if (i >= 65536 || source > ~i || !read(source + i, &ch, 2)) { last_error = 998; return 0; }
                if (!ch) break;
                const unsigned byte = AnsiNarrow(ch);
                if (AnsiWide(byte) != ch) { last_error = 1113; return 0; }
                text.push_back(char(byte));
            }
            if (slot == 4 && !strcasecmp(text.c_str(),"rundll32.exe")) text = XpCompat::Rundll;
            strings += text;
            strings.push_back(0);
        }
        const unsigned frame = Allocate(sizeof info + unsigned(strings.size()));
        if (!frame) { last_error = 8; return 0; }
        for (unsigned slot : {3u,4u,5u,6u,10u})
            if (info[slot] && (slot != 10 || (flags & 3) == 1)) info[slot] += frame;
        if (!write(frame,info,sizeof info) ||
            (!strings.empty() && !write(frame + sizeof info, strings.data(),unsigned(strings.size())))) {
            Free(frame); last_error = 998; return 0;
        }
        const unsigned result = ShellExecuteApi("ShellExecuteExA",&frame), error = last_error;
        const unsigned child = Read32(frame + 56);
        Write32(a[0] + 32,Read32(frame + 32));
        Free(frame);
        if (result && child && (flags & Wait)) {
            const unsigned wait[] = {child,60000};
            WaitForInputIdleApi(wait);
            if (!(flags & Keep)) ThreadApi("CloseHandle",&child);
        }
        if (flags & Keep) Write32(a[0] + 56,child);
        last_error = error;
        return result;
    }
    API_CASE("GetComputerNameExW") {
        // The standalone machine has no DNS domain or cluster aliases.
        unsigned capacity = 0;
        if (a[0] >= 8 || !read(a[2], &capacity, 4)) { last_error = 87; return 0; }
        if (a[0] == 2 || a[0] == 6) { last_error = 1355; return 0; }
        unsigned short data[256] = {};
        const unsigned n = readName("System\\CurrentControlSet\\Control\\ComputerName\\ComputerName",
                                    "ComputerName", data, 256);
        if (!n) { last_error = 2; return 0; }
        if (!a[1] || capacity <= n) {
            const unsigned required = n + 1;
            last_error = write(a[2], &required, 4) ? 234 : 87;
            return 0;
        }
        if (!write(a[1], data, 2 * (n + 1)) || !write(a[2], &n, 4)) { last_error = 87; return 0; }
        return 1;
    }
    API_CASE("DsRoleGetPrimaryDomainInformation") {
        // DSROLE_PRIMARY_DOMAIN_INFO_BASIC. The native networking provider
        // is a standalone workstation, with its configured local workgroup.
        if (a[0] || a[1] != 1) return 50;
        if (!a[2] || !virtual_memory.Access(a[2], 4, true)) return 87;
        unsigned short group[64] = {};
        const unsigned n = readName("System\\CurrentControlSet\\Services\\VxD\\VNETSUP", "Workgroup", group, 64);
        if (!n) return 2;
        constexpr unsigned size = 36;
        const unsigned info = Allocate(size + 2 * (n + 1));
        if (!info) return 8;
        const unsigned basic[9] = {0, 0, info + size};
        static_assert(sizeof basic == size);
        if (!write(info, basic, size) || !write(info + size, group, 2 * (n + 1)) || !write(a[2], &info, 4)) {
            Free(info);
            return 87;
        }
        return 0;
    }
    API_CASE("DsRoleFreeMemory")
        if (a[0]) Free(a[0]);
        return 0;
    // No domain management, server service, or credential UI in this
    // compatibility session. NETID keeps the corresponding actions disabled.
    API_CASE("I_NetNameValidate")
    API_CASE("I_NetPathType")
    API_CASE("DsGetDcNameW")
    API_CASE("NetUnjoinDomain")
    API_CASE("NetJoinDomain")
    API_CASE("NetRenameMachineInDomain")
    API_CASE("NetValidateName")
    API_CASE("NetWkstaGetInfo")
    API_CASE("NetServerGetInfo")
    API_CASE("NetServerSetInfo")
    API_CASE("NetApiBufferFree")
    API_CASE("DnsQueryConfig")
    API_CASE("DnsValidateName_W")
    API_CASE("DnsRecordListFree")
    API_CASE("DnsQuery_W")
    API_CASE("CredUIPromptForCredentialsW")
        return 50; // ERROR_NOT_SUPPORTED
    API_CASE("DnsNameCompareEx_W")
    API_CASE("DnsStatusString")
    API_CASE("DnsHostnameToComputerNameW")
    API_CASE("SetComputerNameExW")
        last_error = 120;
        return 0;
    API_CASE("wsprintfW")
    API_CASE("wvsprintfW") {
        // SYSDM formats its resource strings here before MessageBoxW.
        // Reuse the guest CRT's bounded wide formatter and its x86 va_list.
        if (!a[0] || !a[1] || !virtual_memory.Access(a[0], 2, true) ||
            !virtual_memory.Access(a[1], 2, false)) {
            last_error = 998;
            return 0;
        }
        const unsigned arguments = API_IS(name, "wsprintfW") ? Register(Reg::Esp) + 12 : a[2];
        const unsigned params[] = {a[0], 1024, a[1], arguments};
        const unsigned count = CrtOutputApi("_vsnwprintf", params);
        if (count < 1024) return count;
        const unsigned short end = 0;
        if (a[0] > ~2046u || !write(a[0] + 2046, &end, 2)) return 0;
        return 1024;
    }
    API_CASE("IsOS") {
        // XP's SYSDM picks its own edition string with SHLWAPI ordinal
        // 437. Me's older implementation has no Home or Professional flags.
        const auto &v = XpNt::version;
        const bool workstation = v.product_type == 1, personal = (v.suite & 0x0200) != 0;
        switch (a[0]) {
        case 1: return 1; // NT profile
        case 3: return v.major >= 4;
        case 4: return v.major >= 5;
        case 7: return v.major == 5;
        case 8: return v.major == 5 && workstation;
        case 19: return workstation && personal;
        case 20: return workstation && !personal;
        default: return 0;
        }
    }
    API_CASE("RtlInitUnicodeString")
    API_CASE("RtlInitUnicodeStringEx") {
        UnicodeString text = {};
        if (a[1]) {
            text.buffer = a[1];
            while (text.length < 0xfffc) {
                unsigned short ch = 0;
                if (text.length > ~a[1] || !read(a[1] + text.length, &ch, 2)) return BadAddress;
                if (!ch) break;
                text.length += 2;
            }
            if (text.length == 0xfffc && API_IS(name,"RtlInitUnicodeStringEx")) {
                unsigned short end = 0;
                if (text.length > ~a[1] || !read(a[1]+text.length,&end,2)) return BadAddress;
                if (end) return 0xc0000106; // STATUS_NAME_TOO_LONG
            }
            text.maximum = text.length + 2;
        }
        return write(a[0], &text, sizeof text) ? 0 : BadAddress;
    }
    API_CASE("RtlFreeUnicodeString") {
        UnicodeString text = {};
        if (!read(a[0], &text, sizeof text) || !virtual_memory.Access(a[0], sizeof text, true)) return BadAddress;
        if (text.buffer) {
            if (AllocationSize(text.buffer)) Free(text.buffer);
            else FreeProcessHeapBlock(text.buffer);
        }
        text = {};
        return write(a[0], &text, sizeof text) ? 0 : BadAddress;
    }
    API_CASE("RtlLengthSid")
    API_CASE("RtlCopySid") {
        const bool copy = API_IS(name, "RtlCopySid");
        const unsigned src = copy ? a[2] : a[0];
        unsigned char sid[8 + 15 * 4] = {};
        if (!read(src, sid, 8) || sid[0] != 1 || sid[1] > 15) return copy ? InvalidSid : 0;
        const unsigned size = 8 + sid[1] * 4;
        if (!read(src, sid, size)) return copy ? BadAddress : 0;
        if (!copy) return size;
        if (a[0] < size) return 0xc0000023u; // STATUS_BUFFER_TOO_SMALL
        return write(a[1], sid, size) ? 0 : BadAddress;
    }
    API_CASE("RtlGetNtProductType") {
        auto &store = Registry::System();
        unsigned key = 0;
        bool created = false;
        const Registry::Value *v = nullptr;
        if (store.Open(store.roots[2], "System\\CurrentControlSet\\Control\\ProductOptions", false, key, created) ||
            store.Query(key, "ProductType", v) || !v || v->type != 1 || !v->data) return 0;
        const char *const names[] = {"WinNT", "LanmanNT", "ServerNT"};
        for (unsigned i = 0; i < 3; ++i)
            if (v->size == strlen(names[i]) + 1 && !strncasecmp((const char *)v->data, names[i], v->size)) {
                const unsigned type = i + 1;
                return write(a[0], &type, 4);
            }
        return 0;
    }
    API_CASE("NtQuerySystemInformation") {
        // 32-bit SYSTEM_BASIC_INFORMATION. Use the same single processor,
        // guest address range and page counters as GetSystemInfo and
        // GlobalMemoryStatus. Timer resolution is in units of 100 ns.
        if (a[0] != 0) return 0xc0000003u; // STATUS_INVALID_INFO_CLASS
        constexpr unsigned size = 44;
        if (a[3] && !write(a[3], &size, 4)) return BadAddress;
        if (a[2] < size) return 0xc0000004u; // STATUS_INFO_LENGTH_MISMATCH
        unsigned info[14] = {};
        if (!GuestDemandInfo(info) || !info[1]) return 0xc0000001u;
        const unsigned basic[] = {0, 10000, 4096, info[1], 0, info[1] - 1,
                                  65536, 0x400000, 0x7fffffff, 1, 1};
        static_assert(sizeof basic == size);
        return write(a[1], basic, sizeof basic) ? 0 : BadAddress;
    }
    API_CASE("GetSystemWindowsDirectoryW")
    API_CASE("VerifyVersionInfoW")
    API_CASE("GlobalMemoryStatusEx") {
        unsigned value = 0;
        if (API_IS(name, "GetSystemWindowsDirectoryW")) {
            if (XpUnicodeApi("GetWindowsDirectoryW", a, value)) return value;
        } else if (XpUnicodeApi(name, a, value)) return value;
        last_error = 120;
        return 0;
    }
    // No NT boot manager, paging file or privilege changes on this host.
    // Return errors in the caller's API domain and leave output memory alone.
    API_CASE("RtlAdjustPrivilege") return 0xc0000061u; // STATUS_PRIVILEGE_NOT_HELD
#include "x86_xp_nt_files.inc"
    API_CASE("RestartDialogEx") return 2; // IDCANCEL
    API_CASE("pSetupDoesUserHavePrivilege")
    API_CASE("pSetupIsUserAdmin")
    API_CASE("CheckTokenMembership")
    API_CASE("DeleteProfileW")
    API_CASE("UserEnv124")
        last_error = 120;
        return 0;
    default:
        return NotImplemented;
    }
}
}
