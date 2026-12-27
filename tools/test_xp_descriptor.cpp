// SPDX-License-Identifier: GPL-2.0-or-later
// SHLWAPI builds a guest descriptor before it creates a shared counter.
#include "api_name.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

struct Guest {
    struct Memory {
        bool Access(unsigned p,unsigned n,bool) const { return p && p<1024 && n<=1024-p; }
    } virtual_memory;
    unsigned char bytes[1024]{};
    unsigned last_error = 0, allocated = 0;
    bool Read(unsigned p,void *out,unsigned n) const {
        if (!virtual_memory.Access(p,n,false)) return false;
        memcpy(out,bytes+p,n);
        return true;
    }
    bool Store(unsigned p,const void *in,unsigned n) {
        if (!virtual_memory.Access(p,n,true)) return false;
        memcpy(bytes+p,in,n);
        return true;
    }
    unsigned Read32(unsigned p) const {
        unsigned result;
        assert(Read(p,&result,4));
        return result;
    }
    void Write32(unsigned p,unsigned value) { assert(Store(p,&value,4)); }
    unsigned ProcessHeapBlock(unsigned size) {
        assert(!allocated && size>=8 && size<=40);
        allocated = size;
        return 128;
    }
    void FreeProcessHeapBlock(unsigned p) {
        assert(p==128 && allocated);
        memset(bytes+p,0,allocated);
        allocated = 0;
    }
    unsigned XpNtApi(ApiName name,const unsigned *a) {
        assert(API_IS(name,"RtlLengthSid"));
        unsigned char header[8]{};
        if (!Read(a[0],header,8) || header[0]!=1 || header[1]>15) return 0;
        return 8+header[1]*4;
    }
    unsigned User32ImportApi(ApiName name,const unsigned *) {
        assert(API_IS(name,"GetThreadDesktop"));
        return 0x12345678;
    }
    unsigned Run(ApiName name,std::initializer_list<unsigned> args) {
        unsigned a[11]{}, i = 0;
        for (unsigned word : args) a[i++] = word;
        switch (name.id) {
#include "x86_xp_descriptor.inc"
#include "x86_xp_station.inc"
        default: assert(false);
        }
    }
};
int main() {
    Guest g;
    g.bytes[69] = 1; // SECURITY_WORLD_SID_AUTHORITY
    assert(!g.Run("AllocateAndInitializeSid",{64,9,0,0,0,0,0,0,0,0,72}));
    assert(!g.Run("AllocateAndInitializeSid",{64,1,0,0,0,0,0,0,0,0,1021}));
    assert(!g.allocated);
    assert(g.Run("AllocateAndInitializeSid",{64,1,0,0,0,0,0,0,0,0,72}));
    const unsigned sid=g.Read32(72), acl=256, descriptor=384;
    assert(g.Run("GetLengthSid",{sid})==12 && g.allocated==12);
    assert(g.Read32(sid)==0x101 && g.Read32(sid+4)==0x1000000 && !g.Read32(sid+8));
    assert(!g.Run("InitializeAcl",{acl,7,2}));
    assert(!g.Run("InitializeAcl",{acl,28,7}));
    assert(g.Run("InitializeAcl",{acl,28,2}));
    assert(g.Run("AddAccessAllowedAce",{acl,2,0x100002,sid}));
    assert(g.Read32(acl)==0x1c0002 && g.Read32(acl+4)==1);
    assert(g.Read32(acl+8)==0x140000 && g.Read32(acl+12)==0x100002);
    assert(!memcmp(g.bytes+sid,g.bytes+acl+16,12));
    assert(!g.Run("AddAccessAllowedAce",{acl,2,1,sid}) && g.last_error==1344);
    assert(g.Read32(acl+4)==1 && !g.Read32(acl+28));
    assert(!g.Run("FreeSid",{sid}) && !g.allocated && g.Read32(acl+16)==0x101);
    assert(!g.Run("InitializeSecurityDescriptor",{descriptor,2}));
    assert(g.Run("InitializeSecurityDescriptor",{descriptor,1}));
    assert(g.Run("SetSecurityDescriptorDacl",{descriptor,1,acl,0}));
    assert(g.Read32(descriptor)==0x40001 && g.Read32(descriptor+16)==acl);
    assert(g.Run("SetSecurityDescriptorDacl",{descriptor,1,acl,1}));
    assert(g.Read32(descriptor)==0xc0001);
    assert(g.Run("SetSecurityDescriptorDacl",{descriptor,0,0,0}));
    assert(g.Read32(descriptor)==1);
    puts("PASS XP shared counter SID, ACL, descriptor, lengths and cleanup");
    const unsigned station = g.Run("GetProcessWindowStation",{}), desktop = 0x12345678;
    assert(station && station!=desktop);
    assert(!g.Run("GetUserObjectInformationW",{0,1,100,12,88}) && g.last_error==6);
    assert(!g.Run("GetUserObjectInformationW",{station,1,0,0,88}) && g.last_error==122);
    assert(g.Read32(88)==12 && !g.Read32(108));
    assert(g.Run("GetUserObjectInformationW",{station,1,100,12,88}));
    assert(!g.Read32(100) && !g.Read32(104) && g.Read32(108)==1);
    assert(g.Run("GetUserObjectInformationA",{desktop,1,100,12,0}) && !g.Read32(108));
    assert(!g.Run("GetUserObjectInformationW",{station,2,100,15,88}) && g.last_error==122);
    assert(g.Read32(88)==16 && !g.Read32(100));
    assert(g.Run("GetUserObjectInformationW",{station,2,100,16,88}));
    assert(!memcmp(g.bytes+100,u"WinSta0",16));
    assert(g.Run("GetUserObjectInformationA",{station,3,100,14,88}));
    assert(g.Read32(88)==14 && !memcmp(g.bytes+100,"WindowStation",14));
    assert(g.Run("GetUserObjectInformationA",{desktop,2,100,8,88}));
    assert(g.Read32(88)==8 && !memcmp(g.bytes+100,"Default",8));
    assert(!g.Run("GetUserObjectInformationA",{desktop,2,1018,8,88}) && g.last_error==998);
    assert(!g.Run("GetUserObjectInformationA",{station,99,100,8,88}) && g.last_error==87);
    puts("PASS XP interactive station and desktop flags, handles, lengths and names");
}
