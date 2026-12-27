// SPDX-License-Identifier: GPL-2.0-or-later
// The guest has one interactive window station and one desktop. SHELL32
// checks both names before starting its change notification worker.
    API_CASE("GetProcessWindowStation")
    API_CASE("GetUserObjectInformationW")
    API_CASE("GetUserObjectInformationA") {
        constexpr unsigned station = 0x12345679;
        if (API_IS(name,"GetProcessWindowStation")) return station;
        const bool desktop = a[0] == User32ImportApi("GetThreadDesktop",a);
        if (!desktop && a[0] != station) { last_error = 6; return 0; }
        const bool wide = API_IS(name,"GetUserObjectInformationW");
        const unsigned flags[] = {0,0,desktop ? 0u : 1u}; // WSF_VISIBLE
        const void *data = flags;
        unsigned size = sizeof flags;
        char16_t buffer[16] = {};
        if (a[1] == 2 || a[1] == 3) { // UOI_NAME, UOI_TYPE
            const char *value = a[1] == 2 ? (desktop ? "Default" : "WinSta0")
                                         : (desktop ? "Desktop" : "WindowStation");
            size = unsigned(strlen(value)) + 1;
            data = value;
            if (wide) {
                for (unsigned i=0; i<size; ++i) buffer[i] = value[i];
                size *= 2;
                data = buffer;
            }
        } else if (a[1] != 1) { last_error = 87; return 0; } // UOI_FLAGS
        if (a[4] && (!virtual_memory.Access(a[4],4,true) || !Store(a[4],&size,4))) {
            last_error = 998;
            return 0;
        }
        if (a[3] < size) { last_error = 122; return 0; }
        if (!a[2] || !virtual_memory.Access(a[2],size,true) || !Store(a[2],data,size)) {
            last_error = 998;
            return 0;
        }
        return 1;
    }
