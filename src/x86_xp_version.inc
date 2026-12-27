// SPDX-License-Identifier: GPL-2.0-or-later
// Both OSVERSIONINFOW and OSVERSIONINFOEXW use the first 276 bytes.
// Keep Win9x libraries on their own GetVersionExA path.
    API_CASE("GetVersionExW") {
        unsigned out[71] = {};
        result = 0;
        if (!a[0] || !Read(a[0], out, 4) || (out[0] != 276 && out[0] != 284)) {
            last_error = 87;
            return true;
        }
        const auto &v = XpNt::version;
        out[1] = v.major;
        out[2] = v.minor;
        out[3] = v.build;
        out[4] = 2; // VER_PLATFORM_WIN32_NT
        for (unsigned i = 0; i < 127 && v.service_pack[i]; ++i)
            out[5+i/2] |= AnsiWide(static_cast<unsigned char>(v.service_pack[i])) << (16*(i&1));
        out[69] = v.sp_major | (unsigned(v.sp_minor) << 16);
        out[70] = v.suite | (unsigned(v.product_type) << 16);
        result = Store(a[0], out, out[0]);
        if (!result) last_error = 998;
        return true;
    }
    API_CASE("GlobalMemoryStatusEx") {
        // Use the same guest physical and virtual page counters as the
        // other memory APIs. The XP process has no extended address space.
        unsigned out[16] = {}, status[8] = {};
        result = 0;
        if (!a[0] || !Read(a[0], out, 4) || out[0] != sizeof out) {
            last_error = 87;
            return true;
        }
        const unsigned memory = scratch.Make(sizeof status);
        if (!memory || !Store(memory, status, sizeof status)) { last_error = 8; return true; }
        Api("GlobalMemoryStatus", &memory);
        if (!Read(memory, status, sizeof status) || status[0] != sizeof status) {
            last_error = 8;
            return true;
        }
        out[1] = status[1];
        for (unsigned i = 2; i < 8; ++i) out[2*i-2] = status[i];
        result = Store(a[0], out, sizeof out);
        if (!result) last_error = 998;
        return true;
    }
