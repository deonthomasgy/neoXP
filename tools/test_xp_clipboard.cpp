// SPDX-License-Identifier: GPL-2.0-or-later
// Run the production OLE dispatcher with a synthetic guest address space,
// a local shell data object, and a session clipboard shared by two threads.
#include "api_name.h"
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <utility>

struct Guest {
    struct Memory {
        bool Access(unsigned p, unsigned n, bool) const { return p && p < 16384 && n <= 16384-p; }
    } virtual_memory;
    unsigned char bytes[16384]{};
    unsigned refs = 1, released = 0, thread = 1, sequence = 0;
    bool busy = false, refuse = false, drop = false;
    struct {
        struct {
            bool first = false, second = false;
            unsigned Lookup(const char *path, unsigned &) const {
                if (!strcmp(path,"C:\\first")) return first ? 0 : 2;
                assert(!strcmp(path,"C:\\second"));
                return second ? 0 : 2;
            }
        } store;
    } files;
    unsigned AnsiWide(unsigned c) const { return c; }
    unsigned AnsiNarrow(unsigned c) const { return c<256 ? c : '?'; }
    bool blocks[32]{};
    unsigned sizes[32]{};
    unsigned payload[32]{}, effect = 0;
    struct Clipboard {
        unsigned object = 0, thread = 0, sequence = 0;
        bool setting = false;
    } xp_ole_clipboard;
    static constexpr unsigned GateBase = 0x10000;
    unsigned FindImport(const char *, const char *name) { return !strcmp(name,"XpStreamQuery"); }
    unsigned NewImport(const char *, const char *name, unsigned) { return ApiId(name); }
    unsigned ThreadId() const { return thread; }
    unsigned RegisterMessage(const char *s) const {
        const char *formats[] = {"Preferred DropEffect","Shell IDList Array","TargetCLSID",
                                 "Performed DropEffect","Logical Performed DropEffect","Paste Succeeded"};
        for (unsigned i=0;i<6;++i) if (!strcmp(s,formats[i])) return 0xc001+i;
        return 0;
    }
    unsigned Allocate(unsigned n) {
        assert(n && n<=256);
        for (unsigned i=0; i<32; ++i) if (!blocks[i]) {
            blocks[i] = true;
            sizes[i] = n;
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
        if (format==15 && drop) {
            constexpr char16_t names[]=u"C:\\first\0C:\\second\0";
            const unsigned header[5] = {20,0,0,0,1};
            const unsigned p = Allocate(20+sizeof names);
            assert(Store(p,header,20) && Store(p+20,names,sizeof names));
            return p;
        }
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
        if (API_IS(name,"GlobalAlloc")) return Allocate(a[1] ? a[1] : 1);
        if (API_IS(name,"GlobalLock")) return *a;
        if (API_IS(name,"GlobalUnlock")) return 0;
        if (API_IS(name,"GlobalSize")) return sizes[(*a-4096)/256];
        if (API_IS(name,"GlobalReAlloc")) {
            assert(a[1]<=256);
            sizes[(*a-4096)/256] = a[1];
            return *a;
        }
        assert(API_IS(name,"GlobalFree"));
        Free(*a);
        return 0;
    }
    unsigned persisted = 0, restored = 0;
    unsigned Call(unsigned method, const unsigned *args, unsigned count) {
        if (method==ApiId("XpStreamRead")) return XpExplorerApi("XpStreamRead",args);
        if (method==ApiId("XpStreamWrite")) return XpExplorerApi("XpStreamWrite",args);
        if (args[0]==560) {
            if (method==20 && count==2) {
                const unsigned clsid[4] = {0xabcde,1,2,3};
                assert(Store(args[1],clsid,sizeof clsid));
                return 0;
            }
            if (method==21 && count==3) {
                assert(args[2]==1);
                Write32(608,persisted);
                const unsigned io[] = {args[1],608,4,0};
                return XpExplorerApi("XpStreamWrite",io);
            }
            if (method==22 && count==2) {
                const unsigned io[] = {args[1],612,4,0};
                auto status = XpExplorerApi("XpStreamRead",io);
                if (!status) restored = Read32(612);
                return status;
            }
            if (method==23 && count==3) {
                if (Read32(args[1])!=0x109) return 0x80004002;
                Write32(args[2],560);
                ++refs;
                return 0;
            }
            assert(method==24 && count==1 && refs);
            return --refs;
        }
        assert(args[0] == 64 && refs);
        if (count==1) {
            assert(method==1 || method==2);
            return method==1 ? ++refs : --refs;
        }
        if (count==3 && method==4) {
            if (Read32(args[1])!=0x10e) return 0x80004002;
            ++refs;
            Write32(args[2],args[0]);
            return 0;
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
#include "x86_xp_stream.inc"
#include "x86_xp_persist.inc"
        API_CASE("CoCreateInstance")
            assert(!a[1] && a[2]==1 && Read32(a[3])==0x109);
            if (Read32(a[0])!=0xabcde) return 0x80040154;
            Write32(a[4],560);
            ++refs;
            return 0;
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
    g.Write32(128,4);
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
    // A paste target can report MOVE even when the user canceled.
    // Feedback is private to the proxy. Never consume an incomplete,
    // copied or superseded selection.
    g.drop = true;
    for (unsigned scenario=0; scenario<5; ++scenario) {
        g.thread = 1;
        assert(!g.Run("OleSetClipboard",64));
        g.thread = 2;
        assert(!g.Run("OleGetClipboard",16));
        const unsigned proxy=g.Read32(16);
        g.files.store.first = scenario==0;
        g.files.store.second = scenario<=1;
        if (scenario==2) g.effect=5;
        if (scenario==3) ++g.sequence;
        const unsigned before=g.sequence;
        const unsigned format[] = {0xc004,0,1,~0u,1};
        assert(g.Store(256,format,sizeof format));
        const unsigned block=g.Allocate(4);
        g.Write32(block,2);
        const unsigned medium[]={1,block,0};
        assert(g.Store(400,medium,sizeof medium));
        const unsigned released=g.released;
        const unsigned response = g.Run("ClipSetData",proxy,256,400,0);
        assert(g.released==released && g.Read32(block)==2);
        assert(g.sequence==before && g.payload[15]==123);
        if (scenario<4) {
            assert(response==0x80040064 && g.Run("ClipGetData",proxy,256,420)==0x80040064);
            assert(g.Run("ClipSetData",proxy,256,400,1)==0x80040064 && g.released==released);
            g.Free(block);
        } else {
            assert(!response && !g.Run("ClipGetData",proxy,256,420));
            assert(g.Read32(g.Read32(424))==2);
            g.Free(g.Read32(424));
            g.Write32(256,0xc005);
            assert(!g.Run("ClipSetData",proxy,256,400,1) && g.released==released+1);
        }
        assert(!g.Run("ClipRelease",proxy));
        g.thread=1;
        assert(!g.Run("OleSetClipboard",0) && g.refs==1);
        for (bool used : g.blocks) assert(!used);
    }
    g.drop=false;
    puts("PASS XP cut feedback, two-file completion, cancellation, stale data, copies and ownership");
    // Explorer transfers selected files to a worker using a private stream.
    // The source apartment and the session clipboard can change immediately.
    assert(g.Store(192,iid,sizeof iid));
    g.thread = 1;
    g.payload[13] = 987;
    const unsigned sequence = g.sequence;
    assert(!g.Run("CoMarshalInterThreadInterfaceInStream",192,64,32));
    assert(g.refs==1 && g.sequence==sequence && g.payload[13]==987);
    ++g.sequence;
    g.thread = 2;
    assert(!g.Run("CoGetInterfaceAndReleaseStream",g.Read32(32),192,36));
    const unsigned snapshot = g.Read32(36);
    assert(!g.Run("ClipEnumFormats",snapshot,1,40));
    const unsigned formats = g.Read32(40);
    assert(!g.Run("ClipNext",formats,2,256,28) && g.Read32(28)==2);
    assert(!g.Run("ClipRelease",formats));
    for (unsigned i=0; i<2; ++i) {
        assert(!g.Run("ClipGetData",snapshot,256,400));
        assert(g.Read32(g.Read32(404))==123);
        g.Write32(g.Read32(404),999);
        g.Free(g.Read32(404));
    }
    assert(!g.Run("ClipRelease",snapshot));
    g.thread = 1;
    assert(!g.Run("CoMarshalInterThreadInterfaceInStream",192,64,32));
    g.Write32(192,0x103);
    assert(g.Run("CoGetInterfaceAndReleaseStream",g.Read32(32),192,36)==0x80004002 && !g.Read32(36));
    assert(g.Run("CoMarshalInterThreadInterfaceInStream",192,64,32)==0x80004002 && !g.Read32(32));
    assert(g.refs==1 && g.payload[13]==987);
    for (bool used : g.blocks) assert(!used);
    // XP serializes shell objects when opening a folder in Explore mode.
    // Use a real HGLOBAL stream and guest IPersistStream methods.
    g.Write32(560,576);
    for (auto pair : {std::pair<unsigned,unsigned>{0,23},{2,24},{3,20},{5,22},{6,21}})
        g.Write32(576+4*pair.first,pair.second);
    g.Write32(192,0x109);
    assert(!g.Run("CreateStreamOnHGlobal",0,1,44));
    const unsigned stream = g.Read32(44);
    g.persisted = 4789;
    assert(!g.Run("OleSaveToStream",560,stream));
    assert(g.Run("OleLoadFromStream",stream,192,40)==0x8003001e && !g.Read32(40));
    const unsigned rewind[] = {stream,0,0,0,0};
    assert(!g.XpExplorerApi("XpStreamSeek",rewind));
    assert(!g.Run("OleLoadFromStream",stream,192,40) && g.restored==g.persisted && g.Read32(40)==560);
    const unsigned instance = 560;
    assert(g.refs==2 && g.Call(24,&instance,1)==1);
    assert(!g.XpExplorerApi("XpStreamSeek",rewind));
    g.Write32(192,0x555);
    assert(g.Run("OleLoadFromStream",stream,192,40)==0x80004002 && !g.Read32(40) && g.refs==1);
    assert(!g.Run("XpStreamRelease",stream));
    for (bool used : g.blocks) assert(!used);
    puts("PASS XP stream persistence, independent worker clipboard and reference counts");
    puts("PASS XP OLE clipboard formats, copies, ownership, enumeration, flush and stale data");
}
