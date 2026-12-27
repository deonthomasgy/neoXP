// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the same IBindCtx code used by Explorer against synthetic memory.
#include "api_name.h"
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstring>

struct Guest {
    struct Memory {
        bool Access(unsigned p, unsigned n, bool) const { return p && p < 8192 && n <= 8192-p; }
    } virtual_memory;
    unsigned char bytes[8192]{};
    unsigned refs[2]{1,1};
    bool allocated = false;
    static constexpr unsigned GateBase = 0x10000;
    unsigned FindImport(const char *, const char *) { return 0; }
    unsigned NewImport(const char *, const char *name, unsigned) { return ApiId(name); }
    unsigned Allocate(unsigned n) {
        assert(!allocated && n <= 4096);
        allocated = true;
        return 4096;
    }
    void Free(unsigned p) {
        assert(allocated && p == 4096);
        allocated = false;
        memset(bytes+p,0,4096);
    }
    bool Read(unsigned p, void *out, unsigned n) {
        if (!virtual_memory.Access(p,n,false)) return false;
        memcpy(out,bytes+p,n);
        return true;
    }
    bool Store(unsigned p, const void *in, unsigned n) {
        if (!virtual_memory.Access(p,n,true)) return false;
        memcpy(bytes+p,in,n);
        return true;
    }
    unsigned Read32(unsigned p) {
        unsigned word = 0;
        assert(Read(p,&word,4));
        return word;
    }
    void Write32(unsigned p, unsigned word) { assert(Store(p,&word,4)); }
    unsigned Call(unsigned method, const unsigned *args, unsigned count) {
        assert(count == 1 && (*args == 64 || *args == 68));
        auto &ref = refs[(*args-64)/4];
        assert(ref && (method == 1 || method == 2));
        return method == 1 ? ++ref : --ref;
    }
    unsigned Run(ApiName name, unsigned object, unsigned key = 0, unsigned data = 0) {
        const unsigned a[] = {object,key,data};
        switch (name.id) {
#include "x86_xp_bind.inc"
        default: assert(false);
        }
    }
};

int main()
{
    Guest guest;
    guest.Write32(64,128);
    guest.Write32(68,128);
    guest.Write32(132,1);
    guest.Write32(136,2);
    assert(guest.Store(200,u"Shell",12) && guest.Store(220,u"shell",12));
    assert(guest.Run("CreateBindCtx",1,32) == 0x80070057);
    assert(!guest.Run("CreateBindCtx",0,32));
    const unsigned ctx = guest.Read32(32);
    assert(guest.Read32(ctx) == ctx+8 && guest.Read32(ctx+8+9*4) == ApiId("BindRegisterParam"));
    assert(guest.Run("BindGetParam",ctx,200,48) == 0x80004005 && !guest.Read32(48));
    assert(!guest.Run("BindRegisterParam",ctx,200,64) && guest.refs[0] == 2);
    assert(guest.Run("BindGetParam",ctx,220,48) == 0x80004005 && !guest.Read32(48));
    assert(!guest.Run("BindGetParam",ctx,200,48) && guest.Read32(48) == 64 && guest.refs[0] == 3);
    --guest.refs[0]; // caller releases the returned pointer
    assert(!guest.Run("BindRegisterParam",ctx,200,68));
    assert(guest.refs[0] == 1 && guest.refs[1] == 2);
    assert(!guest.Run("BindRegisterParam",ctx,220,64) && guest.refs[0] == 2);
    assert(!guest.Run("BindRevokeParam",ctx,220) && guest.refs[0] == 1);
    assert(guest.Run("BindRevokeParam",ctx,220) == 1);
    assert(guest.Run("BindGetParam",ctx,200,8190) == 0x80070057);
    assert(guest.Run("BindRegisterParam",ctx,8191,64) == 0x80070057);
    assert(guest.Run("BindRegisterParam",ctx,200,8191) == 0x80070057);
    memset(guest.bytes+256,'A',256);
    assert(guest.Run("BindRegisterParam",ctx,256,64) == 0x80070057);
    assert(guest.Run("BindAddRef",ctx) == 2 && guest.Run("BindRelease",ctx) == 1);
    assert(!guest.Run("BindRelease",ctx));
    assert(!guest.allocated && guest.refs[0] == 1 && guest.refs[1] == 1);
    puts("PASS XP shell bind context, case-sensitive names, ownership and replacement");
}
