// SPDX-License-Identifier: GPL-2.0-or-later
// The guest DOS device namespace is the set of mounted drive letters.
// All aliases must resolve to the same device for the shell's volume test.
    API_CASE("EncryptFileW") {
        // No guest volume advertises FILE_SUPPORTS_ENCRYPTION. Decline
        // the operation without opening or changing the named file.
        last_error = a[0] ? 6014 : 87; // ERROR_VOLUME_NOT_SUPPORT_EFS / ERROR_INVALID_PARAMETER
        return 0;
    }
    API_CASE("QueryDosDeviceW") {
        char16_t out[96]{};
        unsigned count = 0;
        if (a[0]) {
            char16_t device[3]{};
            if (!virtual_memory.Access(a[0],6,false) || !Read(a[0],device,6) ||
                device[1]!=':' || device[2] || (device[0]|32)<'a' || (device[0]|32)>'z') {
                last_error = 2;
                return 0;
            }
            const char letter = char(device[0]&~32);
            if (!files.store.Drive(letter)) { last_error = 2; return 0; }
            const bool cd = files.store.DriveType(letter)==5;
            unsigned index = cd ? 0 : 1;
            for (char c='A'; c<letter; ++c)
                if (files.store.Drive(c) && (files.store.DriveType(c)==5)==cd) ++index;
            char path[64]{};
            snprintf(path,sizeof path,cd ? "\\Device\\CdRom%u" : "\\Device\\HarddiskVolume%u",index);
            while (path[count]) { out[count] = path[count]; ++count; }
            ++count;
        } else {
            for (char c='A'; c<='Z'; ++c) if (files.store.Drive(c)) {
                out[count++] = c;
                out[count++] = ':';
                ++count;
            }
        }
        if (++count > a[2]) { last_error = 122; return 0; }
        if (!a[1] || !virtual_memory.Access(a[1],2*count,true) || !Store(a[1],out,2*count)) {
            last_error = 87;
            return 0;
        }
        return count;
    }
