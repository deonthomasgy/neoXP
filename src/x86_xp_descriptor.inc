// SPDX-License-Identifier: GPL-2.0-or-later
// SHELL32 uses SHLWAPI's named semaphores for shared shell counters.
// SHLWAPI constructs an absolute descriptor in the caller's address space
// before creating the semaphore. These structures stay within the guest.
    API_CASE("AllocateAndInitializeSid") {
        const unsigned count = a[1] & 255;
        unsigned char sid[8 + 8*4] = {1,static_cast<unsigned char>(count)};
        if (count > 8 || !a[10] || !virtual_memory.Access(a[10],4,true) ||
            !a[0] || !virtual_memory.Access(a[0],6,false) || !Read(a[0],sid+2,6)) {
            last_error = 87;
            return 0;
        }
        memcpy(sid+8,a+2,count*4);
        const unsigned size = 8+count*4, p = ProcessHeapBlock(size);
        if (!p || !Store(p,sid,size)) {
            if (p) FreeProcessHeapBlock(p);
            last_error = 8;
            return 0;
        }
        Write32(a[10],p);
        return 1;
    }
    API_CASE("FreeSid") {
        if (a[0]) FreeProcessHeapBlock(a[0]);
        return 0;
    }
    API_CASE("GetLengthSid") return XpNtApi("RtlLengthSid",a);
    API_CASE("InitializeAcl") {
        if (!a[0] || (a[2]!=2 && a[2]!=4) || a[1]<8 || a[1]>65535 ||
            !virtual_memory.Access(a[0],a[1],true)) { last_error=87; return 0; }
        const unsigned header[] = {a[2] | ((a[1]&~3u)<<16),0};
        return Store(a[0],header,sizeof header);
    }
    API_CASE("AddAccessAllowedAce") {
        unsigned acl[2]{};
        const unsigned size = XpNtApi("RtlLengthSid",a+3);
        if (!size || size>68) { last_error = 1337; return 0; }
        if (!a[0] || !virtual_memory.Access(a[0],8,true) || !Read(a[0],acl,8) ||
            (a[1]!=2 && a[1]!=4) || (acl[0]&255)<a[1]) { last_error=1336; return 0; }
        const unsigned length=acl[0]>>16, count=acl[1]&65535;
        if (length<8 || !virtual_memory.Access(a[0],length,true)) { last_error=1336; return 0; }
        unsigned offset=8;
        for (unsigned i=0; i<count; ++i) {
            if (length-offset<4) { last_error=1336; return 0; }
            const unsigned bytes=Read32(a[0]+offset)>>16;
            if (bytes<4 || bytes%4 || bytes>length-offset) { last_error=1336; return 0; }
            offset += bytes;
        }
        if (length-offset < size+8) { last_error=1344; return 0; }
        unsigned ace[19] = {(size+8)<<16,a[2]};
        if (!Read(a[3],ace+2,size) || !Store(a[0]+offset,ace,size+8)) { last_error=87; return 0; }
        Write32(a[0]+4,acl[1]+1);
        return 1;
    }
    API_CASE("InitializeSecurityDescriptor")
    API_CASE("SetSecurityDescriptorDacl") {
        unsigned desc[5] = {1};
        if (!a[0] || !virtual_memory.Access(a[0],sizeof desc,true)) { last_error=87; return 0; }
        if (API_IS(name,"InitializeSecurityDescriptor")) {
            if (a[1]!=1) { last_error=1305; return 0; }
        } else {
            if (!Read(a[0],desc,sizeof desc) || (desc[0]&0x800000ff)!=1) { last_error=1338; return 0; }
            desc[0] &= ~0xc0000u;
            if (a[1]) {
                desc[0] |= a[3] ? 0xc0000u : 0x40000u;
                desc[4] = a[2];
            }
        }
        return Store(a[0],desc,sizeof desc);
    }
