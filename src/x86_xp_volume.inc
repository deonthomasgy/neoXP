// SPDX-License-Identifier: GPL-2.0-or-later
// The XP shell asks about its mounted volume before offering to recycle.
// Use the same geometry, serial, and attributes as the ANSI calls.
    API_CASE("GetDiskFreeSpaceW")
    API_CASE("GetDiskFreeSpaceExW")
    API_CASE("GetVolumeInformationW") {
        if (!XpRuntime::standalone) return false;
        if (!narrow(a[0],false,~0u,true)) {
            result = 0;
            last_error = 1113;
            return true;
        }
        if (!API_IS(name,"GetVolumeInformationW")) {
            ansi = API_IS(name,"GetDiskFreeSpaceW") ? "GetDiskFreeSpaceA" : "GetDiskFreeSpaceExA";
            break;
        }
        for (unsigned i : {1u,6u}) {
            if (!a[i]) continue;
            if (a[i+1] > 260) a[i+1] = 260;
            if (!a[i+1] || !virtual_memory.Access(a[i],2*a[i+1],true)) {
                last_error = a[i+1] ? 87 : 111;
                result = 0;
                return true;
            }
            if (!(a[i] = scratch.Make(a[i+1]))) return false;
        }
        result = Api("GetVolumeInformationA",a);
        if (result)
            for (unsigned i : {1u,6u}) if (a[i] && !widen(args[i],a[i],a[i+1])) return false;
        return true;
    }
