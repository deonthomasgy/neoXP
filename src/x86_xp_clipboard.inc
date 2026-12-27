// SPDX-License-Identifier: GPL-2.0-or-later
// XP SHELL32 uses OLE for file transfers, even between two Explorer views.
// Render the small set of formats supported by the session before returning
// from OleSetClipboard. Keep the source object alive until a flush or a new
// clipboard generation. A different apartment never receives that pointer.
    API_CASE("OleQueryCreateFromData")
    API_CASE("OleQueryLinkFromData") {
        unsigned table = 0, query = 0;
        if (!a[0] || !Read(a[0],&table,4) || !table || table > ~0u-24 ||
            !Read(table+20,&query,4) || !query) return 0x80070057;
        // QueryGetData must not force a delayed clipboard owner to render.
        const bool link = API_IS(name,"OleQueryLinkFromData");
        const unsigned fmt = Allocate(20);
        if (!fmt) return 0x8007000e;
        const unsigned args[] = {a[0],fmt};
        const unsigned candidates[][2] = {
            {RegisterMessage(link ? "Link Source" : "Embedded Object"),link ? 4u : 8u},
            {link ? 0u : RegisterMessage("Embed Source"),8},
            {RegisterMessage("FileNameW"),1}, {RegisterMessage("FileName"),1},
            {3,32}, {8,1}, {2,16}, {14,64}
        };
        unsigned result = 1;
        for (unsigned i=0; i<(link ? 4u : 8u); ++i) {
            if (!candidates[i][0]) continue;
            const unsigned f[5] = {candidates[i][0],0,1,~0u,candidates[i][1]};
            if (!Store(fmt,f,sizeof f)) { result = 0x80070057; break; }
            if (Call(query,args,2) == 0) {
                result = i<4 ? 0 : 0x40001; // S_OK or OLE_S_STATIC
                break;
            }
        }
        Free(fmt);
        return result;
    }
    API_CASE("CoMarshalInterThreadInterfaceInStream")
    API_CASE("CoGetInterfaceAndReleaseStream")
    API_CASE("OleSetClipboard")
    API_CASE("OleIsCurrentClipboard")
    API_CASE("OleFlushClipboard")
    API_CASE("OleGetClipboard")
    API_CASE("ClipQueryInterface")
    API_CASE("ClipAddRef")
    API_CASE("ClipRelease")
    API_CASE("ClipGetData")
    API_CASE("ClipGetDataHere")
    API_CASE("ClipQueryGetData")
    API_CASE("ClipGetCanonical")
    API_CASE("ClipSetData")
    API_CASE("ClipEnumFormats")
    API_CASE("ClipAdvise")
    API_CASE("ClipUnadvise")
    API_CASE("ClipEnumAdvise")
    API_CASE("ClipNext")
    API_CASE("ClipSkip")
    API_CASE("ClipReset")
    API_CASE("ClipClone") {
        constexpr unsigned invalid = 0x80070057, noMemory = 0x8007000e, badFormat = 0x80040064;
        constexpr unsigned badMedium = 0x80040069, cannotOpen = 0x800401d0;
        struct Format { unsigned id, target, aspect, index, medium; };
        struct Medium { unsigned type, handle, owner; };
        static_assert(sizeof(Format) == 20 && sizeof(Medium) == 12);
        struct Object {
            unsigned table, refs, methods[12], iid, sequence, position, count;
            unsigned formats[8], copies[8];
        };
        constexpr unsigned dataIid = 0x10e, enumIid = 0x103;
        auto create = [&](Object init, unsigned out) {
            if (!out || !virtual_memory.Access(out,4,true)) return invalid;
            Write32(out,0);
            struct Slot { const char *name; unsigned count; };
            constexpr Slot data[] = {
                {"ClipQueryInterface",3}, {"ClipAddRef",1}, {"ClipRelease",1},
                {"ClipGetData",3}, {"ClipGetDataHere",3}, {"ClipQueryGetData",2},
                {"ClipGetCanonical",3}, {"ClipSetData",4}, {"ClipEnumFormats",3},
                {"ClipAdvise",5}, {"ClipUnadvise",2}, {"ClipEnumAdvise",2}
            };
            constexpr Slot enumerator[] = {
                {"ClipQueryInterface",3}, {"ClipAddRef",1}, {"ClipRelease",1},
                {"ClipNext",4}, {"ClipSkip",2}, {"ClipReset",1}, {"ClipClone",2}
            };
            const Slot *slots = init.iid == dataIid ? data : enumerator;
            for (unsigned i=0; i<12; ++i) {
                if (i >= 7 && init.iid == enumIid) { init.methods[i] = 0; continue; }
                const auto &slot = slots[i];
                const unsigned prev = FindImport("NEOXP.EXPLORER",slot.name);
                init.methods[i] = prev ? GateBase+16*(prev-1) :
                    NewImport("NEOXP.EXPLORER",slot.name,slot.count);
                if (!init.methods[i]) return noMemory;
            }
            const unsigned p = Allocate(sizeof init);
            if (!p) return noMemory;
            init.table = p+8;
            init.refs = 1;
            if (!Store(p,&init,sizeof init)) { Free(p); return invalid; }
            Write32(out,p);
            return 0u;
        };
#include "x86_xp_marshal.inc"
        if (API_IS(name,"OleGetClipboard") || API_IS(name,"OleSetClipboard") ||
            API_IS(name,"OleFlushClipboard") || API_IS(name,"OleIsCurrentClipboard")) {
            auto &clip = xp_ole_clipboard;
            auto method = [&](unsigned object, unsigned index) {
                unsigned table = 0, fn = 0;
                if (!object || !Read(object,&table,4) || !table || table > ~0u-4*(index+1) ||
                    !Read(table+index*4,&fn,4)) return 0u;
                return fn;
            };
            auto release = [&]() {
                const unsigned old = clip.object;
                clip.object = clip.thread = clip.sequence = 0;
                if (old) if (const unsigned fn = method(old,2)) Call(fn,&old,1);
            };
            const unsigned sequence = ClipboardApi("GetClipboardSequenceNumber",nullptr);
            if (!clip.setting && clip.object && (clip.sequence != sequence || API_IS(name,"OleFlushClipboard")))
                release();
            if (API_IS(name,"OleFlushClipboard")) return clip.setting ? cannotOpen : 0;
            if (API_IS(name,"OleIsCurrentClipboard"))
                return a[0] && clip.object == a[0] && clip.sequence == sequence ? 0 : 1;
            if (API_IS(name,"OleGetClipboard")) {
                if (!a[0] || !virtual_memory.Access(a[0],4,true)) return invalid;
                Write32(a[0],0);
                if (!clip.setting && clip.object && clip.thread == ThreadId()) {
                    const unsigned fn = method(clip.object,1);
                    if (!fn) return cannotOpen;
                    const unsigned current = clip.object;
                    Call(fn,&current,1);
                    Write32(a[0],current);
                    return 0;
                }
            }
            const unsigned effect = RegisterMessage("Preferred DropEffect");
            const unsigned items = RegisterMessage("Shell IDList Array");
            const unsigned supported[] = {15,effect,items,13,1,8}; // HDROP, shell formats, text, DIB
            if (API_IS(name,"OleGetClipboard")) {
                Object init{};
                init.iid = dataIid;
                init.sequence = sequence;
                for (unsigned format : supported)
                    if (format && ClipboardApi("IsClipboardFormatAvailable",&format))
                        init.formats[init.count++] = format;
                return create(init,a[0]);
            }
            if (clip.setting) return cannotOpen;
            const unsigned obj = a[0];
            const unsigned get = method(obj,3), addRef = method(obj,1), drop = method(obj,2);
            if (obj && (!get || !addRef || !drop)) return invalid;
            const unsigned scratch = obj ? Allocate(sizeof(Format)+8*sizeof(Medium)) : 0;
            if (obj && !scratch) return noMemory;
            clip.setting = true;
            unsigned count = 0, formats[8][2]{}, result = 0;
            if (obj) {
                Call(addRef,&obj,1);
                for (unsigned format : supported) {
                    if (!format) continue;
                    const Format request{format,0,1,~0u,1};
                    Medium data{};
                    const unsigned at = scratch + sizeof(Format) + count*sizeof(Medium);
                    const unsigned args[] = {obj,scratch,at};
                    if (!Store(scratch,&request,sizeof request) || !Store(at,&data,sizeof data)) {
                        result = invalid;
                        break;
                    }
                    if (Call(get,args,3) != 0) continue;
                    if (!Read(at,&data,sizeof data) || data.type != 1 || !data.handle) {
                        XpExplorerApi("ReleaseStgMedium",&at);
                        continue;
                    }
                    formats[count][0] = format;
                    formats[count++][1] = data.handle;
                }
                if (!result && !count) result = badFormat;
            }
            if (!result) result = SetXpClipboardData(formats,count);
            for (unsigned i=0; i<count; ++i) {
                const unsigned at = scratch + sizeof(Format) + i*sizeof(Medium);
                XpExplorerApi("ReleaseStgMedium",&at);
            }
            if (scratch) Free(scratch);
            if (!result) {
                release();
                if (obj) {
                    clip.object = obj;
                    clip.thread = ThreadId();
                    clip.sequence = ClipboardApi("GetClipboardSequenceNumber",nullptr);
                }
            } else if (obj) Call(drop,&obj,1);
            clip.setting = false;
            return result;
        }
        const unsigned p = a[0];
        Object cur{};
        if (!p || !virtual_memory.Access(p,sizeof cur,true) || !Read(p,&cur,sizeof cur) ||
            cur.table != p+8 || !cur.refs || (cur.iid != dataIid && cur.iid != enumIid) ||
            cur.count > 8 || cur.position > cur.count) return invalid;
        if (API_IS(name,"ClipQueryInterface")) {
            unsigned id[4]{};
            if (!a[2] || !virtual_memory.Access(a[2],4,true) || !Read(a[1],id,sizeof id)) return invalid;
            Write32(a[2],0);
            if ((id[0] && id[0]!=cur.iid) || id[1] || id[2]!=0xc0 || id[3]!=0x46000000)
                return 0x80004002;
            if (cur.refs == ~0u) return noMemory;
            Write32(p+4,cur.refs+1);
            Write32(a[2],p);
            return 0;
        }
        if (API_IS(name,"ClipAddRef")) {
            if (cur.refs != ~0u) Write32(p+4,++cur.refs);
            return cur.refs;
        }
        if (API_IS(name,"ClipRelease")) {
            Write32(p+4,--cur.refs);
            if (!cur.refs) {
                if (cur.iid==dataIid)
                    for (unsigned copy : cur.copies) if (copy) LocalMemoryApi("GlobalFree",&copy);
                Free(p);
            }
            return cur.refs;
        }
        if (cur.iid == enumIid) {
            constexpr unsigned pos = offsetof(Object,position);
            if (API_IS(name,"ClipClone")) return create(cur,a[1]);
            if (API_IS(name,"ClipReset")) { Write32(p+pos,0); return 0; }
            const unsigned n = a[1] < cur.count-cur.position ? a[1] : cur.count-cur.position;
            if (API_IS(name,"ClipNext")) {
                if ((!a[3] && a[1]!=1) || (a[3] && !virtual_memory.Access(a[3],4,true)) ||
                    (n && (!a[2] || !virtual_memory.Access(a[2],n*sizeof(Format),true)))) return invalid;
                for (unsigned i=0; i<n; ++i) {
                    const Format fmt{cur.formats[cur.position+i],0,1,~0u,1};
                    if (!Store(a[2]+i*sizeof fmt,&fmt,sizeof fmt)) return invalid;
                }
                if (a[3]) Write32(a[3],n);
            } else if (!API_IS(name,"ClipSkip")) return invalid;
            Write32(p+pos,cur.position+n);
            return n == a[1] ? 0 : 1;
        }
        if (API_IS(name,"ClipEnumFormats")) {
            if (a[1] != 1) return 0x80004001; // DATADIR_GET only
            cur.iid = enumIid;
            memset(cur.copies,0,sizeof cur.copies);
            cur.position = 0;
            return create(cur,a[2]);
        }
        if (API_IS(name,"ClipAdvise") || API_IS(name,"ClipUnadvise") || API_IS(name,"ClipEnumAdvise"))
            return 0x80040003; // OLE_E_ADVISENOTSUPPORTED
        if (API_IS(name,"ClipGetCanonical")) {
            if (!a[2] || !virtual_memory.Access(a[2],sizeof(Format),true)) return invalid;
            Write32(a[2]+4,0);
            return 0x40130; // DATA_S_SAMEFORMATETC
        }
#include "x86_xp_feedback.inc"
        const bool query = API_IS(name,"ClipQueryGetData");
        if (!query && !API_IS(name,"ClipGetData")) return 0x80004001;
        Format fmt{};
        if (!Read(a[1],&fmt,sizeof fmt)) return invalid;
        fmt.id &= 0xffff;
        if (!query) {
            const Medium blank{};
            if (!a[2] || !virtual_memory.Access(a[2],sizeof blank,true) ||
                !Store(a[2],&blank,sizeof blank)) return invalid;
        }
        if (fmt.aspect != 1) return 0x8004006b;
        if (fmt.index != ~0u) return 0x80040068;
        if (!(fmt.medium & 1)) return badMedium;
        if (fmt.target) return 0x80040065;
        unsigned index = 0;
        while (index<cur.count && cur.formats[index]!=fmt.id) ++index;
        if (index==cur.count) return badFormat;
        const unsigned source = cur.copies[index];
        if (!source && cur.sequence != ClipboardApi("GetClipboardSequenceNumber",nullptr)) return badFormat;
        if (query) return 0;
        unsigned block = 0;
        if (source) {
            const unsigned bytes = LocalMemoryApi("GlobalSize",&source);
            const unsigned alloc[] = {0x42,bytes};
            block = LocalMemoryApi("GlobalAlloc",alloc);
            const unsigned src = LocalMemoryApi("GlobalLock",&source);
            const unsigned dst = block ? LocalMemoryApi("GlobalLock",&block) : 0;
            unsigned copied = 0;
            unsigned char buffer[1024];
            while (src && dst && copied < bytes) {
                const unsigned n = bytes-copied < sizeof buffer ? bytes-copied : unsigned(sizeof buffer);
                if (!Read(src+copied,buffer,n) || !Store(dst+copied,buffer,n)) break;
                copied += n;
            }
            if (src) LocalMemoryApi("GlobalUnlock",&source);
            if (dst) LocalMemoryApi("GlobalUnlock",&block);
            if (copied!=bytes) {
                if (block) LocalMemoryApi("GlobalFree",&block);
                return noMemory;
            }
        } else block = CopyXpClipboardData(fmt.id,cur.sequence);
        if (!block) return badFormat;
        const Medium result{1,block,0};
        if (Store(a[2],&result,sizeof result)) return 0;
        LocalMemoryApi("GlobalFree",&block);
        return invalid;
    }
