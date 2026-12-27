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
    API_CASE("VerifyVersionInfoW") {
        // OSVERSIONINFOEXW, a VER_* type mask and three bits per field
        // in the condition mask (a 64-bit argument on the x86 stack).
        const auto &v = XpNt::version;
        unsigned info[71] = {};
        const unsigned fields = a[1];
        result = 0;
        if (!fields || fields > 0xff || !a[0] || !Read(a[0],info,sizeof info) || info[0]!=sizeof info) {
            last_error = 87;
            return true;
        }
        const unsigned actual[] = {v.minor,v.major,v.build,2,v.sp_minor,v.sp_major,v.suite,v.product_type};
        const unsigned target[] = {info[2],info[1],info[3],info[4],info[69]>>16,info[69]&65535,
                                   info[70]&65535,(info[70]>>16)&255};
        bool match = true, decided = false;
        unsigned remaining = fields & 0x33;
        // Major, minor and service pack form a hierarchical comparison.
        // Build, platform, product type and suite are independent tests.
        for (unsigned i : {1u,0u,5u,4u,2u,3u,7u,6u}) {
            if (!(fields & (1u<<i))) continue;
            const unsigned op = (a[2] >> (3*i)) & 7;
            if (!op || (i==6 ? op<6 : op>5)) { last_error = 87; return true; }
            const unsigned x = actual[i], y = target[i];
            if (remaining) {
                remaining &= ~(1u<<i);
                if (decided || (remaining && x==y)) continue;
                decided = true;
            }
            switch (op) {
            case 1: match &= x==y; break;
            case 2: match &= x>y; break;
            case 3: match &= x>=y; break;
            case 4: match &= x<y; break;
            case 5: match &= x<=y; break;
            case 6: match &= (x&y)==y; break;
            case 7: match &= !y || (x&y)!=0; break;
            }
        }
        result = match;
        if (!result) last_error = 1150; // ERROR_OLD_WIN_VERSION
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
