// SPDX-License-Identifier: GPL-2.0-or-later
// Module paths requested by the XP shell and programs.
    API_CASE("GetModuleFileNameW") return textOut("GetModuleFileNameA", 1, 2);
    API_CASE("GetWindowsDirectoryW") return textOut("GetWindowsDirectoryA", 0, 1);
    API_CASE("GetSystemDirectoryW") return textOut("GetSystemDirectoryA", 0, 1);
    API_CASE("GetTempPathW") return textOut("GetTempPathA", 1, 0);
    API_CASE("GetModuleHandleW")
        if (!narrow(a[0], false, ~0u, true)) return false;
        ansi = "GetModuleHandleA";
        break;
    API_CASE("LoadLibraryW")
        if (!narrow(a[0], false, ~0u, true)) return false;
        result = Api("LoadLibraryA", a);
        return true;
    API_CASE("LoadLibraryExW")
        if (!narrow(a[0], false, ~0u, true)) return false;
        result = Api("LoadLibraryExA", a);
        return true;
    API_CASE("CreateSemaphoreW")
        if (!narrow(a[3], false, ~0u, true)) return false;
        ansi = "CreateSemaphoreA";
        break;
    API_CASE("CreateMutexW")
        if (!narrow(a[2])) return false;
        ansi = "CreateMutexA";
        break;
    API_CASE("OpenEventW")
        if (!narrow(a[2])) return false;
        ansi = "OpenEventA";
        break;
    API_CASE("GetCurrentDirectoryW") {
        const unsigned capacity = a[0], dest = a[1];
        if (capacity > 32768 || (capacity && (!dest || !(a[1] = scratch.Make(capacity))))) return false;
        result = Api("GetCurrentDirectoryA", a);
        return !result || result >= capacity || widen(dest, a[1], capacity);
    }
    API_CASE("GetPrivateProfileIntW")
        // XP uses a nonzero sentinel for absent desktop.ini text and
        // background colors. Preserve it when translating the lookup.
        if (!narrow(a[0]) || !narrow(a[1]) || !narrow(a[3], false, ~0u, true)) return false;
        ansi = "GetPrivateProfileIntA";
        break;
    API_CASE("GetPrivateProfileStringW")
        if (!a[0] || !a[1] || !narrow(a[0]) || !narrow(a[1]) || !narrow(a[2]) ||
            !narrow(a[5], false, ~0u, true)) return false;
        return textOut("GetPrivateProfileStringA", 3, 4);
    API_CASE("FindWindowW")
        if (!narrow(a[0], true) || !narrow(a[1])) return false;
        ansi = "FindWindowA";
        break;
    API_CASE("RegisterClipboardFormatW")
        if (!narrow(a[0])) return false;
        ansi = "RegisterClipboardFormatA";
        break;
    API_CASE("GetClassNameW") return textOut("GetClassNameA", 1, 2);
    API_CASE("GetClassLongW") ansi = "GetClassLongA"; break;
    API_CASE("SetClassLongW") ansi = "SetClassLongA"; break;
    API_CASE("GetPropW")
    API_CASE("SetPropW")
    API_CASE("RemovePropW")
        if (!narrow(a[1], true)) return false;
        ansi = API_IS(name, "GetPropW") ? "GetPropA" : API_IS(name, "SetPropW") ? "SetPropA" : "RemovePropA";
        break;
    API_CASE("RegDeleteValueW")
    API_CASE("RegDeleteKeyW")
        if (!narrow(a[1], false, ~0u, true)) { result = 1113; return true; }
        ansi = API_IS(name, "RegDeleteValueW") ? "RegDeleteValueA" : "RegDeleteKeyA";
        break;
    API_CASE("RegSetValueW")
        if (!narrow(a[1], false, ~0u, true) || !narrow(a[3], false, ~0u, true)) {
            result = 1113;
            return true;
        }
        ansi = "RegSetValueA";
        break;
    API_CASE("RegEnumKeyW")
    API_CASE("RegEnumKeyExW")
    API_CASE("RegQueryInfoKeyW")
    API_CASE("RegEnumValueW") {
        // Registry names and class names count characters. Only the value
        // data length is measured in bytes, including for wide strings.
        const bool value = API_IS(name, "RegEnumValueW");
        const bool basic = API_IS(name, "RegEnumKeyW");
        const bool info = API_IS(name, "RegQueryInfoKeyW");
        const unsigned nameSlot = info ? 1 : 2;
        const unsigned nameDest = a[nameSlot], classDest = a[5], dataDest = a[6], typeDest = a[5];
        unsigned chars = basic ? a[3] : 0, classChars = 0, bytes = 0;
        auto reserve = [&](unsigned slot, unsigned length) {
            if (length > 65536) return false;
            a[slot] = scratch.Make(length ? length : 1);
            return a[slot] != 0;
        };
        result = 87;
        if (nameDest) {
            if (!basic && (!a[nameSlot + 1] || !Read(a[nameSlot + 1], &chars, 4))) return true;
            if (!reserve(nameSlot, chars)) return true;
        }
        if (!info && !basic && !value && classDest &&
            (!a[6] || !Read(a[6], &classChars, 4) || !reserve(5, classChars))) return true;
        if (value) {
            if (dataDest && (!a[7] || !Read(a[7], &bytes, 4) || !reserve(6, bytes))) return true;
            if (!reserve(5, 4)) return true;
        }
        result = Api(info ? "RegQueryInfoKeyA" : value ? "RegEnumValueA" :
                     basic ? "RegEnumKeyA" : "RegEnumKeyExA", a);
        if (result && result != 234) return true;
        if (!result && nameDest && !widen(nameDest, a[nameSlot], chars)) { result = 87; return true; }
        if (!result && !info && !basic && !value && classDest && !widen(classDest, a[5], classChars)) {
            result = 87;
            return true;
        }
        if (!value) return true;
        unsigned type = 0, length = 0;
        if (!Read(a[5], &type, 4) || (typeDest && !Store(typeDest, &type, 4))) { result = 87; return true; }
        if (!a[7]) return true;
        if (!Read(a[7], &length, 4) || length > 65536) { result = 87; return true; }
        const bool wide = type == 1 || type == 2 || type == 7;
        const unsigned needed = wide ? length * 2 : length;
        if (!Store(a[7], &needed, 4)) { result = 87; return true; }
        if (result || !dataDest) return true;
        if (needed > bytes) { result = 234; return true; }
        if (dataDest > ~0u - needed) { result = 87; return true; }
        for (unsigned i = 0; i < length; ++i) {
            unsigned char c = 0;
            if (!Read(a[6] + i, &c, 1)) { result = 87; return true; }
            const unsigned short unit = wide ? AnsiWide(c) : c;
            if (!Store(dataDest + (wide ? 2 * i : i), &unit, wide ? 2 : 1)) { result = 87; return true; }
        }
        return true;
    }
    API_CASE("LoadBitmapW") ansi = "LoadBitmapA"; break;
    API_CASE("GetClassInfoExW")
    API_CASE("GetClassInfoW") {
        const bool extended = API_IS(name, "GetClassInfoExW");
        const unsigned klass = a[1], dest = a[2];
        if (!narrow(a[1], true) || dest > ~0u - 48) return false;
        result = Api(extended ? "GetClassInfoExA" : "GetClassInfoA", a);
        // The returned pointer must refer to the original name, not scratch.
        if (result && !Store(dest + (extended ? 40 : 36), &klass, 4)) result = 0;
        return true;
    }
    API_CASE("GetLocaleInfoW") {
        const unsigned dest = a[2], capacity = a[3];
        const bool signature = (a[1] & 0x1fffffff) == 0x58;
        if (signature || (a[1] & 0x20000000)) {
            // Binary records use character counts even though the contents
            // (a font signature or a DWORD) have no character encoding.
            if (capacity && capacity < (signature ? 16u : 2u)) {
                result = 0;
                last_error = 122;
                return true;
            }
            a[3] = capacity ? (signature ? 32 : 4) : 0;
            result = Api("GetLocaleInfoA", a) / 2;
            return true;
        }
        if (capacity > 65536 || (capacity && !dest)) return false;
        if (capacity && !(a[2] = scratch.Make(capacity))) return false;
        result = Api("GetLocaleInfoA", a);
        if (result && capacity && (result > capacity || !widen(dest, a[2], result))) result = 0;
        return true;
    }
    API_CASE("SystemParametersInfoW") {
        if (a[0] == 0x14) { // SPI_SETDESKWALLPAPER
            // Preserve USER's special reload and resize sentinels.
            if (a[2] < 0xfffffffeu && !narrow(a[2], false, ~0u, true)) return false;
            ansi = "SystemParametersInfoA";
            break;
        }
        if (a[0] == 0x1f) { // SPI_GETICONTITLELOGFONT
            const unsigned dest = a[2];
            if (!dest || a[1] < 92) return false;
            a[1] = 60;
            a[2] = scratch.Make(60);
            if (!a[2]) return false;
            result = Api("SystemParametersInfoA", a);
            if (result && !widenFont(dest, a[2])) result = 0;
            return true;
        }
        if (a[0] == 0x29 || a[0] == 0x2d) {
            // XP's NONCLIENTMETRICS and ICONMETRICS have the same fields
            // in ANSI and Unicode except for their embedded LOGFONTs.
            // The shell's DirectUI elements source their font from the latter.
            const bool icons = a[0] == 0x2d;
            const unsigned dest = a[2], bytes = icons ? 76 : 340;
            const unsigned wide = icons ? 108 : 500;
            unsigned size = 0;
            if (!dest || dest > ~0u - wide || !Read(dest, &size, 4) || size != wide ||
                (a[1] && a[1] != size)) return false;
            a[1] = bytes;
            a[2] = scratch.Make(bytes);
            if (!a[2] || !Store(a[2], &bytes, 4)) return false;
            result = Api("SystemParametersInfoA", a);
            if (!result) return true;
            unsigned offset = 4;
            constexpr unsigned nonclient[] = {24, 92, 160, 220, 280};
            constexpr unsigned icon[] = {16};
            const auto *fonts = icons ? icon : nonclient;
            for (unsigned i = 0; i < (icons ? 1u : 5u); ++i) {
                unsigned char dimensions[20];
                const unsigned gap = fonts[i] - offset;
                if ((gap && (!Read(a[2] + offset, dimensions, gap) ||
                             !Store(dest + offset + i * 32, dimensions, gap))) ||
                    !widenFont(dest + fonts[i] + i * 32, a[2] + fonts[i])) {
                    result = 0;
                    break;
                }
                offset = fonts[i] + 60;
            }
            return true;
        }
        // SPI_GETDRAGFULLWINDOWS, MINIMIZEDMETRICS and WORKAREA have
        // identical input and output layouts on both entry points.
        if (a[0] != 0x26 && a[0] != 0x2b && a[0] != 0x2c && a[0] != 0x2f && a[0] != 0x30)
            return false;
        ansi = "SystemParametersInfoA";
        break;
    }
    API_CASE("GetUserNameW") {
        const unsigned dest = a[0];
        unsigned capacity = 0;
        if (!a[1] || !Read(a[1], &capacity, 4) || capacity > 65536) return false;
        if (dest && !(a[0] = scratch.Make(capacity ? capacity : 1))) return false;
        result = Api("GetUserNameA", a);
        if (result && !widen(dest, a[0], capacity)) result = 0;
        return true;
    }
    API_CASE("GetMenuStringW") {
        // XP SHELL32 locates its temporary menu insertion point by caption.
        // A null buffer or zero capacity asks for the length only.
        if (!a[2] || !a[3]) {
            a[3] = 0;
            result = Api("GetMenuStringA",a);
            return true;
        }
        return textOut("GetMenuStringA",2,3);
    }
    API_CASE("InsertMenuItemW")
    API_CASE("SetMenuItemInfoW") {
        // MENUITEMINFOW differs only in the encoding of dwTypeData.
        // Legacy MIIM_TYPE stores a bitmap handle there for non-text items.
        unsigned fields[12] = {};
        if (!Read(a[3], fields, 4) || (fields[0] != 44 && fields[0] != 48) ||
            !Read(a[3], fields, fields[0])) return false;
        const bool text = (fields[1] & 0x40) || ((fields[1] & 0x10) && !(fields[2] & 0x904));
        if (text && !narrow(fields[9])) return false;
        a[3] = scratch.Make(fields[0]);
        if (!a[3] || !Store(a[3], fields, fields[0])) return false;
        ansi = API_IS(name, "InsertMenuItemW") ? "InsertMenuItemA" : "SetMenuItemInfoA";
        break;
    }
    API_CASE("GetMenuItemInfoW") {
        unsigned fields[12] = {};
        const unsigned dest = a[3];
        if (!Read(dest, fields, 4) || (fields[0] != 44 && fields[0] != 48) ||
            !Read(dest, fields, fields[0])) return false;
        const unsigned text = fields[9], capacity = fields[10];
        const bool queryText = (fields[1] & 0x50) != 0 && text && capacity;
        if (queryText) {
            if (capacity > 65536 || !(fields[9] = scratch.Make(capacity))) return false;
        }
        const unsigned buffer = fields[9];
        a[3] = scratch.Make(fields[0]);
        if (!a[3] || !Store(a[3], fields, fields[0])) return false;
        result = Api("GetMenuItemInfoA", a);
        if (!result) return true;
        if (!Read(a[3], fields, fields[0])) return false;
        if (queryText && fields[9] == buffer) {
            fields[9] = text;
            if (fields[10] < capacity && !widen(text, buffer, fields[10] + 1)) return false;
        }
        if (!Store(dest, fields, fields[0])) result = 0;
        return true;
    }
    API_CASE("CharUpperBuffW")
    API_CASE("CharLowerBuffW") {
        const unsigned dest = a[0];
        if (!narrow(a[0], false, a[1], true)) return false;
        result = Api(API_IS(name, "CharUpperBuffW") ? "CharUpperBuffA" : "CharLowerBuffA", a);
        if (result > a[1]) return false;
        for (unsigned i = 0; i < result; ++i) {
            unsigned char ch = 0;
            if (!Read(a[0] + i, &ch, 1)) return false;
            const unsigned short unit = AnsiWide(ch);
            if (!Store(dest + 2 * i, &unit, 2)) return false;
        }
        return true;
    }
    API_CASE("SendMessageCallbackW")
        if (a[1] != 0x7f) return false; // WM_GETICON uses handles only
        ansi = "SendMessageCallbackA";
        break;
    API_CASE("SendNotifyMessageW")
        if (a[1] == 0x1a && a[3]) return false; // WM_SETTINGCHANGE may carry text
        ansi = "SendNotifyMessageA";
        break;
    API_CASE("CreateProcessW") {
        if (!XpRuntime::standalone || strcasecmp(modules[0].path,"C:\\WINDOWS\\explorer.exe"))
            return false;
        // ShellExecute supplies a normal STARTUPINFO with an inherited
        // environment. Explicit Unicode environment blocks need a separate
        // conversion and are unsupported here.
        if ((a[5] & 0x400) && a[6]) { result = 0; last_error = 50; return true; }
        unsigned startup[17] = {};
        if (!a[8] || !Read(a[8], startup, sizeof startup) || startup[0] != sizeof startup)
            return false;
        const unsigned linkTitle = startup[3];
        for (unsigned *p : {a, a + 1, a + 7, startup + 1, startup + 2, startup + 3})
            if (!narrow(*p, false, ~0u, true)) { last_error = 1113; result = 0; return true; }
        if (!a[0]) return false;
        const char *exe = ReadString(a[0]);
        // SHELL32 checks external property handlers through the installed
        // verifier. Its result controls whether Explorer loads the server.
        if (strcasecmp(exe,"C:\\WINDOWS\\explorer.exe") && strcasecmp(exe,XpCompat::Rundll) &&
            strcasecmp(exe,XpCompat::Control) && strcasecmp(exe,XpCompat::Verifier) &&
            !XpCompat::DesktopProgram(exe)) {
            // An installed executable may require unavailable NT services.
            // Return an ordinary failure to XP's ShellExecute so it keeps
            // its error dialog, focus and Run retry path.
            result = 0;
            last_error = 50; // ERROR_NOT_SUPPORTED
            return true;
        }
        const bool editor = XpCompat::Notepad(exe);
        if ((startup[11] & 0x800) && linkTitle) { // STARTF_TITLEISLINKNAME
            const unsigned directory = scratch.Make(260);
            const unsigned args[16] = {linkTitle,startup[3],a[0],directory};
            if (directory && XpExplorerApi("XPLinkDirectory",args)) a[7] = directory;
        }
        a[8] = scratch.Make(sizeof startup);
        if (!a[8] || !Store(a[8], startup, sizeof startup)) return false;
        a[5] &= ~0x400u;
        result = Api("CreateProcessA",a);
        if (result && editor && a[1]) {
            const auto error = last_error;
            XpExplorerApi("XPRecentDocument",a);
            last_error = error;
        }
        return true;
    }
    API_CASE("InsertMenuW")
    API_CASE("ModifyMenuW")
        if (!(a[2] & 0x904) && !narrow(a[4])) return false;
        ansi = API_IS(name,"InsertMenuW") ? "InsertMenuA" : "ModifyMenuA";
        break;
