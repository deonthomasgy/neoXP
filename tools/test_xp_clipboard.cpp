// SPDX-License-Identifier: GPL-2.0-or-later
// Run the production OLE dispatcher with a synthetic guest address space,
// a local shell data object, and a session clipboard shared by two threads.
#include "api_name.h"
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <initializer_list>

struct Guest {
    struct Memory {
        bool Access(unsigned p, unsigned n, bool) const { return p && p < 16384 && n <= 16384-p; }
    } virtual_memory;
    unsigned char bytes[16384]{};
    unsigned refs = 1, released = 0, thread = 1, sequence = 0;
    bool busy = false, refuse = false;
    bool blocks[32]{};
    unsigned payload[32]{}, effect = 0;
    struct Clipboard {
        unsigned object = 0, thread = 0, sequence = 0;
        bool setting = false;
    } xp_ole_clipboard;
    static constexpr unsigned GateBase = 0x10000;
    unsigned FindImport(const char *, const char *) { return 0; }
    unsigned NewImport(const char *, const char *name, unsigned) { return ApiId(name); }
    unsigned ThreadId() const { return thread; }
    unsigned RegisterMessage(const char *s) const {
        return !strcmp(s,"Preferred DropEffect") ? 0xc001 : 0xc002;
    }
    unsigned Allocate(unsigned n) {
        assert(n && n<=256);
        for (unsigned i=0; i<32; ++i) if (!blocks[i]) {
            blocks[i] = true;
            return 4096+256*i;
        }
        return 0;
    }
    void Free(unsigned p) {
        assert(p>=4096 && p<12288 && !(p%256) && blocks[(p-4096)/256]);
        blocks[(p-4096)/256] = false;
        memset(bytes+p,0,256);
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
        unsigned value = 0;
        assert(Read(p,&value,4));
        return value;
    }
    void Write32(unsigned p, unsigned value) { assert(Store(p,&value,4)); }
    unsigned ClipboardApi(ApiName name, const unsigned *a) {
        if (API_IS(name,"GetClipboardSequenceNumber")) return sequence;
        assert(API_IS(name,"IsClipboardFormatAvailable"));
        return *a == 0xc001 ? effect != 0 : *a < 32 && payload[*a] != 0;
    }
    unsigned CopyXpClipboardData(unsigned format, unsigned seq) {
        if (sequence != seq || !ClipboardApi("IsClipboardFormatAvailable",&format)) return 0;
        const unsigned p = Allocate(4);
        Write32(p,format==0xc001 ? effect : payload[format]);
        return p;
    }
    unsigned SetXpClipboardData(const unsigned (*formats)[2], unsigned count) {
        if (busy) return 0x800401d0;
        ++sequence;
        memset(payload,0,sizeof payload);
        effect = 0;
        for (unsigned i=0; i<count; ++i) {
            auto &v = formats[i][0]==0xc001 ? effect : payload[formats[i][0]];
            v = Read32(formats[i][1]);
        }
        return 0;
    }
    unsigned LocalMemoryApi(ApiName name, const unsigned *a) {
        assert(API_IS(name,"GlobalFree"));
        Free(*a);
        return 0;
    }
    unsigned Call(unsigned method, const unsigned *args, unsigned count) {
        assert(args[0] == 64 && refs);
        if (count==1) {
            assert(method==1 || method==2);
            return method==1 ? ++refs : --refs;
        }
        assert(count == 3 && method == 3);
        assert(Read32(args[1]+8)==1 && Read32(args[1]+12)==~0u && Read32(args[1]+16)==1);
        const unsigned format = Read32(args[1]);
        if (refuse || (format != 15 && format != 0xc001)) return 0x80040064;
        const unsigned block = Allocate(4);
        Write32(block,format == 15 ? 123 : 2);
        Write32(args[2],1);
        Write32(args[2]+4,block);
        return 0;
    }
    unsigned XpExplorerApi(ApiName name, const unsigned *a) {
        switch (name.id) {
#include "x86_xp_clipboard.inc"
        API_CASE("ReleaseStgMedium")
            assert(Read32(*a)==1 && !Read32(*a+8));
            Free(Read32(*a+4));
            ++released;
            return 0;
        default: assert(false);
        }
    }
    unsigned Run(ApiName name, unsigned p=0, unsigned q=0, unsigned r=0, unsigned s=0) {
        const unsigned a[] = {p,q,r,s};
        return XpExplorerApi(name,a);
    }
};

int main() {
    Guest g;
    g.Write32(64,128);
    for (unsigned i=1; i<=3; ++i) g.Write32(128+4*i,i);
    assert(g.Run("OleGetClipboard",16383)==0x80070057);
    assert(g.Run("OleSetClipboard",1024)==0x80070057);
    g.payload[13] = 45;
    g.refuse = true;
    assert(g.Run("OleSetClipboard",64)==0x80040064 && g.payload[13]==45 && g.refs==1);
    g.refuse = false;
    g.busy = true;
    assert(g.Run("OleSetClipboard",64)==0x800401d0 && g.refs==1 && g.released==2);
    assert(g.payload[13]==45);
    g.busy = false;
    assert(!g.Run("OleSetClipboard",64) && g.refs==2 && g.released==4);
    assert(!g.payload[13] && g.payload[15]==123 && g.effect==2);
    assert(!g.Run("OleIsCurrentClipboard",64));
    assert(!g.Run("OleGetClipboard",16) && g.Read32(16)==64 && g.refs==3);
    --g.refs;
    g.thread = 2;
    assert(!g.Run("OleGetClipboard",16));
    const unsigned obj = g.Read32(16);
    assert(obj != 64 && g.Read32(obj+20)==ApiId("ClipGetData"));
    const unsigned iid[4] = {0x10e,0,0xc0,0x46000000};
    assert(g.Store(192,iid,sizeof iid));
    assert(!g.Run("ClipQueryInterface",obj,192,20) && g.Read32(20)==obj);
    assert(g.Run("ClipRelease",obj)==1);
    g.Write32(192,0x103);
    assert(g.Run("ClipQueryInterface",obj,192,20)==0x80004002 && !g.Read32(20));
    assert(!g.Run("ClipEnumFormats",obj,1,20));
    const unsigned en = g.Read32(20);
    assert(!g.Run("ClipNext",en,1,256) && g.Read32(256)==15);
    assert(!g.Run("ClipClone",en,24));
    const unsigned clone = g.Read32(24);
    assert(g.Run("ClipNext",clone,2,320,28)==1 && g.Read32(28)==1 && g.Read32(320)==0xc001);
    assert(g.Run("ClipSkip",en,2)==1);
    assert(!g.Run("ClipReset",en));
    assert(g.Run("ClipNext",en,2,16380,28)==0x80070057);
    assert(!g.Run("ClipNext",en,2,256,28) && g.Read32(28)==2);
    assert(!g.Run("ClipQueryGetData",obj,256));
    assert(!g.Run("ClipGetData",obj,256,400));
    const unsigned copy = g.Read32(404);
    assert(g.Read32(copy)==123);
    g.Write32(copy,456);
    assert(g.payload[15]==123);
    g.Free(copy);
    g.Write32(272,4);
    assert(g.Run("ClipGetData",obj,256,400)==0x80040069 && !g.Read32(404));
    g.Write32(272,1);
    g.thread = 1;
    assert(!g.Run("OleFlushClipboard") && g.refs==1 && g.payload[15]==123);
    assert(g.Run("OleIsCurrentClipboard",64)==1);
    assert(!g.Run("OleSetClipboard",64) && g.refs==2);
    assert(g.Run("ClipQueryGetData",obj,256)==0x80040064);
    ++g.sequence;
    assert(g.Run("OleIsCurrentClipboard",64)==1 && g.refs==1);
    assert(!g.Run("OleSetClipboard",0) && !g.payload[15] && !g.effect);
    for (unsigned p : {en,clone,obj}) assert(!g.Run("ClipRelease",p));
    for (bool used : g.blocks) assert(!used);
    puts("PASS XP OLE clipboard formats, copies, ownership, enumeration, flush and stale data");
}
