// SPDX-License-Identifier: GPL-2.0-or-later
// XP's travel log writes the current folder into an HGLOBAL, keeps the
// handle after releasing the writer, and opens it again when travelling.
// Each clone has its own seek pointer. The movable block and its size are
// shared, including when GlobalReAlloc moves the underlying storage.
    API_CASE("StgCreateDocfileOnILockBytes") {
        // SHIMGVW requests IPropertySetStorage on a temporary compound
        // file when opening a TIFF. Report the absent structured storage
        // provider so the viewer can load the pixels without that metadata.
        if (!a[3] || !virtual_memory.Access(a[3],4,true)) return 0x80030009;
        Write32(a[3],0);
        if (!a[0]) return 0x80030009;
        if (a[2]) return 0x80030057; // Reserved
        return 0x80030001; // STG_E_INVALIDFUNCTION
    }
    API_CASE("CreateILockBytesOnHGlobal")
    API_CASE("GetHGlobalFromILockBytes")
    API_CASE("XpLockBytesReadAt")
    API_CASE("XpLockBytesWriteAt")
    API_CASE("XpLockBytesFlush")
    API_CASE("CreateStreamOnHGlobal")
    API_CASE("GetHGlobalFromStream")
    API_CASE("XpStreamQuery")
    API_CASE("XpStreamRetain")
    API_CASE("XpStreamRelease")
    API_CASE("XpStreamRead")
    API_CASE("XpStreamWrite")
    API_CASE("XpStreamSeek")
    API_CASE("XpStreamResize")
    API_CASE("XpStreamCopyTo")
    API_CASE("XpStreamCommit")
    API_CASE("XpStreamRevert")
    API_CASE("XpStreamLock")
    API_CASE("XpStreamUnlock")
    API_CASE("XpStreamStat")
    API_CASE("XpStreamClone") {
        constexpr unsigned invalid = 0x80070057, badPointer = 0x80030009, noMemory = 0x8007000e;
        constexpr unsigned badSeek = 0x80030001, tooLarge = 0x80030070;
        struct Stream { unsigned table, refs, backing, position, methods[14]; } stream{};
        struct Backing { unsigned refs, handle, size, owned; } block{};
        auto writable = [&](unsigned p, unsigned n) { return p && virtual_memory.Access(p,n,true); };
        const bool bytes = API_IS(name,"CreateILockBytesOnHGlobal");
        if (bytes || API_IS(name,"CreateStreamOnHGlobal")) {
            if (!writable(a[2],4)) return invalid;
            Write32(a[2],0);
            if (a[0] && LocalMemoryApi("GlobalFlags",a) == 0x8000) return invalid;
            struct Slot { const char *name; unsigned count; };
            constexpr Slot streams[] = {
                {"XpStreamQuery",3}, {"XpStreamRetain",1}, {"XpStreamRelease",1},
                {"XpStreamRead",4}, {"XpStreamWrite",4}, {"XpStreamSeek",5},
                {"XpStreamResize",3}, {"XpStreamCopyTo",6}, {"XpStreamCommit",2},
                {"XpStreamRevert",1}, {"XpStreamLock",6}, {"XpStreamUnlock",6},
                {"XpStreamStat",3}, {"XpStreamClone",2}
            };
            constexpr Slot lockBytes[] = {
                {"XpStreamQuery",3}, {"XpStreamRetain",1}, {"XpStreamRelease",1},
                {"XpLockBytesReadAt",6}, {"XpLockBytesWriteAt",6}, {"XpLockBytesFlush",1}, {"XpStreamResize",3},
                {"XpStreamLock",6}, {"XpStreamUnlock",6}, {"XpStreamStat",3}
            };
            const Slot *slots = bytes ? lockBytes : streams;
            for (unsigned i=0; i<(bytes ? 10u : 14u); ++i) {
                const unsigned index = FindImport("NEOXP.EXPLORER",slots[i].name);
                stream.methods[i] = index ? GateBase+16*(index-1) :
                    NewImport("NEOXP.EXPLORER",slots[i].name,slots[i].count);
                if (!stream.methods[i]) return noMemory;
            }
            const unsigned p = Allocate(sizeof stream);
            if (!p) return noMemory;
            stream.table = p+offsetof(Stream,methods);
            stream.refs = 1;
            stream.backing = Allocate(sizeof block);
            if (!stream.backing) { Free(p); return noMemory; }
            const unsigned alloc[] = {2,0}; // GMEM_MOVEABLE
            block = {1,a[0] ? a[0] : LocalMemoryApi("GlobalAlloc",alloc),
                     a[0] ? LocalMemoryApi("GlobalSize",a) : 0,a[1]};
            if (!block.handle || !Store(stream.backing,&block,sizeof block) || !Store(p,&stream,sizeof stream)) {
                if (!a[0] && block.handle) LocalMemoryApi("GlobalFree",&block.handle);
                Free(stream.backing);
                Free(p);
                return noMemory;
            }
            Write32(a[2],p);
            return 0;
        }
        const unsigned p = a[0];
        const unsigned index = FindImport("NEOXP.EXPLORER","XpStreamQuery");
        if (!index || !writable(p,sizeof stream) || !Read(p,&stream,sizeof stream) || !stream.refs ||
            stream.table != p+offsetof(Stream,methods) || stream.methods[0] != GateBase+16*(index-1) ||
            !writable(stream.backing,sizeof block) || !Read(stream.backing,&block,sizeof block) ||
            !block.refs || !block.handle) return invalid;
        const unsigned at = FindImport("NEOXP.EXPLORER","XpLockBytesReadAt");
        const bool positional = at && stream.methods[3] == GateBase+16*(at-1);
        if (API_IS(name,"GetHGlobalFromStream") || API_IS(name,"GetHGlobalFromILockBytes")) {
            if (positional != API_IS(name,"GetHGlobalFromILockBytes")) return invalid;
            if (!writable(a[1],4)) return invalid;
            Write32(a[1],block.handle);
            return 0;
        }
        if (API_IS(name,"XpStreamQuery")) {
            unsigned iid[4]{};
            if (!writable(a[2],4) || !Read(a[1],iid,sizeof iid)) return invalid;
            Write32(a[2],0);
            constexpr unsigned sequential[] = {0x0c733a30,0x11ce2a1c,0xaa00e5ad,0x3d774400};
            const unsigned self = positional ? 0x0a : 0x0c; // ILockBytes or IStream
            if (((iid[0] && iid[0]!=self) || iid[1] || iid[2]!=0xc0 || iid[3]!=0x46000000) &&
                (positional || memcmp(iid,sequential,sizeof iid))) return 0x80004002;
            if (stream.refs == ~0u) return noMemory;
            Write32(p+4,stream.refs+1);
            Write32(a[2],p);
            return 0;
        }
        if (API_IS(name,"XpStreamRetain")) {
            if (stream.refs < ~0u) Write32(p+4,++stream.refs);
            return stream.refs;
        }
        if (API_IS(name,"XpStreamRelease")) {
            if (--stream.refs) Write32(p+4,stream.refs);
            else {
                if (--block.refs) Write32(stream.backing,block.refs);
                else {
                    if (block.owned) LocalMemoryApi("GlobalFree",&block.handle);
                    Free(stream.backing);
                }
                Free(p);
            }
            return stream.refs;
        }
        if (API_IS(name,"XpStreamClone")) {
            if (!writable(a[1],4)) return invalid;
            Write32(a[1],0);
            if (block.refs == ~0u) return noMemory;
            const unsigned clone = Allocate(sizeof stream);
            stream.table = clone+offsetof(Stream,methods);
            stream.refs = 1;
            if (!clone || !Store(clone,&stream,sizeof stream)) {
                if (clone) Free(clone);
                return noMemory;
            }
            Write32(stream.backing,block.refs+1);
            Write32(a[1],clone);
            return 0;
        }
        if (API_IS(name,"XpStreamStat")) {
            if (!writable(a[1],72)) return badPointer;
            unsigned stat[18] = {0,positional ? 3u : 2u,block.size}; // STGTY_LOCKBYTES or STGTY_STREAM
            stat[10] = 2; // STGM_READWRITE
            return Store(a[1],stat,sizeof stat) ? 0 : badPointer;
        }
        if (API_IS(name,"XpStreamSeek")) {
            if (a[3] > 2 || (a[4] && !writable(a[4],8))) return invalid;
            const unsigned base = !a[3] ? 0 : a[3]==1 ? stream.position : block.size;
            const unsigned position = base+a[1];
            if (a[2]+unsigned(position<base)) return badSeek;
            Write32(p+offsetof(Stream,position),position);
            if (a[4]) { Write32(a[4],position); Write32(a[4]+4,0); }
            return 0;
        }
        auto resize = [&](unsigned size) {
            if (size == block.size) return true;
            if (size > 0x7fffffffu) return false;
            const unsigned args[] = {block.handle,size,0x42}; // GMEM_MOVEABLE | GMEM_ZEROINIT
            const unsigned handle = LocalMemoryApi("GlobalReAlloc",args);
            if (!handle) return false;
            block.handle = handle;
            block.size = size;
            return Store(stream.backing,&block,sizeof block);
        };
        if (API_IS(name,"XpStreamResize")) return !a[2] && resize(a[1]) ? 0 : tooLarge;
        // ILockBytes carries an explicit ULARGE_INTEGER offset on every
        // transfer. Sharing the copier must never alter an IStream cursor.
        const bool write = API_IS(name,"XpStreamWrite") || API_IS(name,"XpLockBytesWriteAt");
        if (write || API_IS(name,"XpStreamRead") || API_IS(name,"XpLockBytesReadAt")) {
            if (positional != (API_IS(name,"XpLockBytesReadAt") || API_IS(name,"XpLockBytesWriteAt"))) return invalid;
            const bool high = positional && a[2];
            if (positional) {
                stream.position = a[1];
                a += 2; // Skip both words of the offset.
            }
            if (a[3]) {
                if (!writable(a[3],4)) return badPointer;
                Write32(a[3],0);
            }
            if (high && a[2]) return write ? tooLarge : 1;
            const unsigned available = stream.position < block.size ? block.size-stream.position : 0;
            const unsigned count = write || a[2] < available ? a[2] : available;
            if (!count) return a[2] ? 1 : 0;
            if (!a[1] || !virtual_memory.Access(a[1],count,!write)) return badPointer;
            if (write && (count > ~stream.position ||
                    (count > available && !resize(stream.position+count)))) return tooLarge;
            const unsigned data = LocalMemoryApi("GlobalLock",&block.handle);
            if (!data) return noMemory;
            const unsigned start = data+stream.position;
            const unsigned src = write ? a[1] : start, dst = write ? start : a[1];
            unsigned char buffer[1024];
            unsigned copied = 0;
            while (copied < count) {
                const unsigned n = count-copied < sizeof buffer ? count-copied : sizeof buffer;
                if (!Read(src+copied,buffer,n) || !Store(dst+copied,buffer,n)) break;
                copied += n;
            }
            LocalMemoryApi("GlobalUnlock",&block.handle);
            if (!positional) Write32(p+offsetof(Stream,position),stream.position+copied);
            if (a[3]) Write32(a[3],copied);
            return copied != count ? badPointer : count == a[2] ? 0 : 1;
        }
        // These are direct (non-transacted) writes. Region locking and
        // transfer to a second stream are not implemented by this adapter.
        if (API_IS(name,"XpStreamCommit") || API_IS(name,"XpLockBytesFlush")) return 0;
        if (positional) return 0x80030001; // No region locking on HGLOBAL
        return 0x80004001;
    }
