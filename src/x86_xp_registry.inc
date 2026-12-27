// SPDX-License-Identifier: GPL-2.0-or-later
// Registry names use the host's ANSI code page. The Windows API reports
// registry value sizes in bytes for both its narrow and wide entry points.
    API_CASE("RegQueryValueW") {
        // The desktop reads the default value of a context-menu handler
        // with the older (subkey, data, byte count) form.
        if (!narrow(a[1],false,~0u,true)) { result = 1113; return true; }
        const unsigned data = a[2], size = a[3];
        unsigned capacity = 0;
        if (!size || !virtual_memory.Access(size,4,true) ||
            (data && !Read(size,&capacity,4))) { result = 87; return true; }
        a[2] = 0;
        result = Api("RegQueryValueA",a);
        if (result) return true;
        unsigned count = 0;
        if (!Read(size,&count,4) || count > 65536) { result = 234; return true; }
        const unsigned needed = count * 2;
        if (data && count && capacity >= needed) {
            a[2] = scratch.Make(count);
            if (!a[2]) { result = 8; return true; }
            result = Api("RegQueryValueA",a);
            if (!result && !widen(data,a[2],count)) result = 87;
        } else if (data && capacity < needed) result = 234;
        if (!Store(size,&needed,4)) result = 87;
        return true;
    }
    API_CASE("RegOpenKeyW")
    API_CASE("RegOpenKeyExW")
    API_CASE("RegCreateKeyW")
    API_CASE("RegCreateKeyExW")
    API_CASE("RegSetValueExW")
    API_CASE("RegQueryValueExW") {
        if (!narrow(a[1], false, ~0u, true)) { result = 1113; return true; }
        if (API_IS(name, "RegCreateKeyExW") && !narrow(a[3], false, ~0u, true)) {
            result = 1113;
            return true;
        }
        auto textType = [](unsigned type) { return type == 1 || type == 2 || type == 7; };
        if (API_IS(name, "RegSetValueExW")) {
            if (textType(a[3])) {
                if ((a[5] & 1) || (a[5] && !a[4])) { result = 87; return true; }
                // Using the explicit size preserves the embedded zeros of REG_MULTI_SZ.
                a[5] /= 2;
                if (!narrow(a[4], false, a[5], true)) { result = 1113; return true; }
            }
            ansi = "RegSetValueExA";
            break;
        }
        if (API_IS(name, "RegQueryValueExW")) {
            if (a[4] && !a[5]) { result = 87; return true; }
            const unsigned typeOut = a[3], dataOut = a[4], sizeOut = a[5];
            unsigned capacity = 0, type = 0, bytes = 0;
            if (dataOut && !Read(sizeOut, &capacity, 4)) return false;
            // Ask for the type before passing the caller's buffer. A 4-byte
            // REG_DWORD and a 4-byte narrow string need different capacities.
            a[3] = scratch.Make(8);
            if (!a[3]) { result = 8; return true; }
            a[4] = 0;
            a[5] = a[3] + 4;
            if (!Store(a[5], &bytes, 4)) return false;
            result = Api("RegQueryValueExA", a);
            if (result) return true;
            if (!Read(a[3], &type, 4) || !Read(a[5], &bytes, 4)) return false;
            if (bytes > 65536) { result = 234; return true; }
            const unsigned needed = textType(type) ? bytes * 2 : bytes;
            if ((typeOut && !Store(typeOut, &type, 4)) || (sizeOut && !Store(sizeOut, &needed, 4))) return false;
            if (!dataOut || !bytes) return true;
            if (capacity < needed) { result = 234; return true; }
            a[4] = textType(type) ? scratch.Make(bytes) : dataOut;
            if (!a[4]) { result = 8; return true; }
            result = Api("RegQueryValueExA", a);
            if (result || !textType(type)) return true;
            if (dataOut > ~0u - needed) return false;
            for (unsigned i = 0; i < bytes; ++i) {
                unsigned char ch = 0;
                if (!Read(a[4] + i, &ch, 1)) return false;
                const unsigned short w = AnsiWide(ch);
                if (!Store(dataOut + 2 * i, &w, 2)) return false;
            }
            return true;
        }
        ansi = API_IS(name, "RegOpenKeyW") ? "RegOpenKeyA" :
               API_IS(name, "RegOpenKeyExW") ? "RegOpenKeyExA" :
               API_IS(name, "RegCreateKeyW") ? "RegCreateKeyA" : "RegCreateKeyExA";
        break;
    }
