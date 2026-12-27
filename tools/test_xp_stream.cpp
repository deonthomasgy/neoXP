// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the travel log's HGLOBAL stream adapter with synthetic guest memory.
#include "api_name.h"
#include <cassert>
#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

struct TestGuest {
    static constexpr unsigned GateBase = 0x70000000;
    unsigned char bytes[65536]{};
    struct {
        bool Access(unsigned p, unsigned n, bool) const { return p && p<65536 && n<=65536-p; }
    } virtual_memory;
    bool Read(unsigned p, void *data, unsigned n) {
        if (!virtual_memory.Access(p,n,false)) return false;
        memcpy(data,bytes+p,n);
        return true;
    }
    bool Store(unsigned p, const void *data, unsigned n) {
        if (!virtual_memory.Access(p,n,true)) return false;
        memcpy(bytes+p,data,n);
        return true;
    }
    unsigned Read32(unsigned p) { unsigned n = 0; assert(Read(p,&n,4)); return n; }
    void Write32(unsigned p, unsigned n) { assert(Store(p,&n,4)); }
    std::vector<std::string> names;
    unsigned FindImport(const char *, const char *name) {
        for (unsigned i=0; i<names.size(); ++i) if (names[i] == name) return i+1;
        return 0;
    }
    unsigned NewImport(const char *, const char *name, unsigned) {
        const unsigned gate = GateBase+16*names.size();
        names.emplace_back(name);
        return gate;
    }
    unsigned next = 2048, live = 0;
    unsigned Allocate(unsigned size) {
        const unsigned p = next;
        next += size;
        assert(next <= 8192);
        ++live;
        return p;
    }
    void Free(unsigned p) { assert(live && p>=2048 && p<next); --live; }
    // One movable HGLOBAL. Move the storage on each growth to catch users
    // that retain a GlobalLock address across IStream calls.
    static constexpr unsigned handle = 0x1012;
    unsigned data = 0, size = 0, locks = 0;
    unsigned LocalMemoryApi(ApiName name, const unsigned *a) {
        if (API_IS(name,"GlobalAlloc")) {
            assert(!data && a[0]==2 && !a[1]);
            data = 8192;
            return handle;
        }
        if (API_IS(name,"GlobalFlags")) return a[0]==handle && data ? 0 : 0x8000;
        assert(a[0]==handle && data);
        if (API_IS(name,"GlobalSize")) return size;
        if (API_IS(name,"GlobalLock")) { ++locks; return data; }
        if (API_IS(name,"GlobalUnlock")) { assert(locks); return --locks; }
        assert(!locks);
        if (API_IS(name,"GlobalFree")) { data = size = 0; return 0; }
        assert(API_IS(name,"GlobalReAlloc"));
        if (a[1] > 8192) return 0;
        const unsigned fresh = data==8192 ? 16384 : 8192;
        memset(bytes+fresh,0,a[1]);
        memcpy(bytes+fresh,bytes+data,a[1] < size ? a[1] : size);
        size = a[1];
        data = fresh;
        return handle;
    }
    unsigned call(ApiName name, std::initializer_list<unsigned> args) {
        const unsigned *a = args.begin();
        switch (name.id) {
#include "x86_xp_stream.inc"
        default: assert(false); return ~0u;
        }
    }
};

int main()
{
    TestGuest app;
    constexpr unsigned out = 128, buf = 256, length = 512, stat = 544;
    assert(app.call("CreateStreamOnHGlobal",{123,0,out}) == 0x80070057 && !app.Read32(out));
    assert(!app.call("CreateStreamOnHGlobal",{0,0,out}));
    const unsigned stream = app.Read32(out);
    assert(stream && app.names.size()==14);
    assert(!app.call("GetHGlobalFromStream",{stream,out}));
    const unsigned memory = app.Read32(out);
    const unsigned iid[4] = {12,0,0xc0,0x46000000};
    assert(app.Store(buf,iid,16));
    assert(!app.call("XpStreamQuery",{stream,buf,out}) && app.Read32(out)==stream);
    assert(app.call("XpStreamRelease",{stream})==1);
    app.Write32(buf,0xfeed1234u);
    assert(!app.call("XpStreamWrite",{stream,buf,4,length}) && app.Read32(length)==4);
    assert(!app.call("XpStreamClone",{stream,out}));
    const unsigned clone = app.Read32(out);
    assert(clone && clone!=stream && !app.call("XpStreamSeek",{clone,~3u,~0u,2,out}));
    assert(!app.Read32(out) && !app.Read32(out+4));
    assert(app.call("XpStreamSeek",{clone,~0u,~0u,1,0})==0x80030001);
    app.Write32(buf,0x12345678);
    assert(!app.call("XpStreamWrite",{stream,buf,4,0}));
    assert(!app.call("XpStreamStat",{clone,stat,1}) && app.Read32(stat+8)==8);
    assert(app.call("XpStreamRead",{clone,buf,12,length})==1);
    assert(app.Read32(length)==8 && app.Read32(buf)==0xfeed1234u && app.Read32(buf+4)==0x12345678);
    assert(app.call("XpStreamRead",{clone,buf,1,length})==1 && !app.Read32(length));
    assert(app.call("XpStreamResize",{stream,8193,0})==0x80030070);
    assert(app.call("XpStreamResize",{stream,0,1})==0x80030070);
    assert(!app.call("XpStreamRelease",{stream}) && !app.call("XpStreamRelease",{clone}));
    assert(app.data && !app.locks && !app.live);
    // Reopen the handle as the travel log does. Transfer ownership this time.
    assert(!app.call("CreateStreamOnHGlobal",{memory,1,out}));
    const unsigned reader = app.Read32(out);
    assert(!app.call("XpStreamRead",{reader,buf,8,0}) && app.Read32(buf+4)==0x12345678);
    assert(!app.call("XpStreamSeek",{reader,0,0,0,0}));
    assert(app.call("XpStreamRead",{reader,65534,8,length})==0x80030009 && !app.Read32(length));
    assert(!app.call("XpStreamRelease",{reader}));
    assert(!app.data && !app.locks && !app.live);
    // The viewer uses the same movable storage via ILockBytes. Verify the
    // vtable order, interface identity, independent offsets and ownership.
    assert(!app.call("CreateILockBytesOnHGlobal",{0,0,out}));
    const unsigned bytes = app.Read32(out), table = app.Read32(bytes);
    const char *slots[] = {"XpStreamQuery","XpStreamRetain","XpStreamRelease","XpLockBytesReadAt",
        "XpLockBytesWriteAt","XpLockBytesFlush","XpStreamResize","XpStreamLock","XpStreamUnlock","XpStreamStat"};
    for (unsigned i=0; i<10; ++i)
        assert(app.Read32(table+4*i) == TestGuest::GateBase + 16*(app.FindImport("",slots[i])-1));
    assert(!app.call("GetHGlobalFromILockBytes",{bytes,out}) && app.Read32(out)==memory);
    assert(app.call("GetHGlobalFromStream",{bytes,out})==0x80070057);
    assert(app.Store(buf,iid,16));
    assert(app.call("XpStreamQuery",{bytes,buf,out})==0x80004002 && !app.Read32(out));
    app.Write32(buf,10);
    assert(!app.call("XpStreamQuery",{bytes,buf,out}) && app.Read32(out)==bytes);
    assert(app.call("XpStreamRelease",{bytes})==1);
    app.Write32(buf,0x12345678);
    assert(!app.call("XpLockBytesWriteAt",{bytes,4,0,buf,4,length}) && app.Read32(length)==4);
    assert(!app.call("XpStreamStat",{bytes,stat,1}) && app.Read32(stat+4)==3 && app.Read32(stat+8)==8);
    for (unsigned n=0; n<2; ++n) {
        assert(app.call("XpLockBytesReadAt",{bytes,0,0,buf,12,length})==1 && app.Read32(length)==8);
        assert(!app.Read32(buf) && app.Read32(buf+4)==0x12345678);
    }
    assert(app.call("XpLockBytesReadAt",{bytes,0,1,buf,2,length})==1 && !app.Read32(length));
    assert(app.call("XpLockBytesWriteAt",{bytes,0,1,buf,2,length})==0x80030070 && !app.Read32(length));
    assert(app.call("XpLockBytesReadAt",{bytes,0,0,65534,8,length})==0x80030009 && !app.Read32(length));
    assert(!app.call("XpStreamResize",{bytes,6,0}) && !app.call("XpLockBytesFlush",{bytes}));
    assert(app.call("XpStreamLock",{bytes,0,0,1,0,1})==0x80030001);
    assert(app.call("StgCreateDocfileOnILockBytes",{bytes,0x1012,0,out})==0x80030001 && !app.Read32(out));
    assert(!app.call("XpStreamRelease",{bytes}) && app.data && !app.live);
    assert(!app.call("CreateILockBytesOnHGlobal",{memory,1,out}));
    assert(!app.call("XpStreamRelease",{app.Read32(out)}));
    assert(!app.data && !app.locks && !app.live);
}
