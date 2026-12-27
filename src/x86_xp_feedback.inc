// SPDX-License-Identifier: GPL-2.0-or-later
// XP's paste worker writes target and effect formats back through
// IDataObject::SetData. Keep them on this rendered object. The live source
// object belongs to another apartment and cannot be called on this thread.
        if (API_IS(name,"ClipSetData")) {
            Format fmt{};
            Medium medium{};
            if (!a[1] || !a[2] || !Read(a[1],&fmt,sizeof fmt) || !Read(a[2],&medium,sizeof medium))
                return invalid;
            fmt.id &= 65535;
            const unsigned performed = RegisterMessage("Performed DropEffect");
            const bool target = fmt.id==RegisterMessage("TargetCLSID");
            if (!fmt.id || (!target && fmt.id!=performed &&
                fmt.id!=RegisterMessage("Logical Performed DropEffect") &&
                fmt.id!=RegisterMessage("Paste Succeeded"))) return badFormat;
            if (fmt.aspect!=1) return 0x8004006b;
            if (fmt.index!=~0u) return 0x80040068;
            if (fmt.target) return 0x80040065;
            const unsigned bytes = target ? 16 : 4;
            if (!(fmt.medium&1) || medium.type!=1 || !medium.handle ||
                LocalMemoryApi("GlobalSize",&medium.handle)<bytes) return badMedium;
            unsigned i=0;
            while (i<cur.count && cur.formats[i]!=fmt.id) ++i;
            if (i==8) return noMemory;
            unsigned value[4]{};
            const unsigned in = LocalMemoryApi("GlobalLock",&medium.handle);
            const bool got = in && Read(in,value,bytes);
            if (in) LocalMemoryApi("GlobalUnlock",&medium.handle);
            if (!got) return badMedium;
            if (!target && value[0]==2 && cur.sequence && !cur.copies[0]) {
                // SHELL32 may report MOVE even on a failed or canceled paste.
                // XP clears its cut clipboard when it reads the feedback.
                // Accept MOVE only for a cut whose entire original HDROP
                // selection is gone. Copies, partial moves, independent drags
                // and newer clipboard generations must remain untouched.
                const auto &clip = xp_ole_clipboard;
                auto current = [&]() {
                    return !clip.setting && clip.object && clip.sequence==cur.sequence &&
                        cur.sequence==ClipboardApi("GetClipboardSequenceNumber",nullptr);
                };
                if (!current()) return badFormat;
                const unsigned preferred = CopyXpClipboardData(RegisterMessage("Preferred DropEffect"),cur.sequence);
                if (!preferred) return badFormat;
                const unsigned ptr = LocalMemoryApi("GlobalLock",&preferred);
                const bool cut = ptr && LocalMemoryApi("GlobalSize",&preferred)>=4 && Read32(ptr)==2;
                if (ptr) LocalMemoryApi("GlobalUnlock",&preferred);
                LocalMemoryApi("GlobalFree",&preferred);
                if (!cut) return badFormat;
                const unsigned filesBlock = CopyXpClipboardData(15,cur.sequence);
                if (!filesBlock) return badFormat;
                const unsigned size = LocalMemoryApi("GlobalSize",&filesBlock);
                const unsigned data = LocalMemoryApi("GlobalLock",&filesBlock);
                auto moved = [&]() {
                    unsigned header[5]{};
                    if (!data || size<sizeof header || data>~0u-size ||
                        !Read(data,header,sizeof header) || header[0]<sizeof header) return false;
                    const unsigned width = header[4] ? 2 : 1;
                    unsigned at=header[0], count=0;
                    char path[260]{};
                    unsigned length=0;
                    while (at<=size-width) {
                        unsigned short c=0;
                        if (!Read(data+at,&c,width)) return false;
                        at+=width;
                        if (c) {
                            if (length==259 || (width==2 && AnsiWide(AnsiNarrow(c))!=c)) return false;
                            path[length++]=char(width==2 ? AnsiNarrow(c) : c);
                            continue;
                        }
                        if (!length) return count!=0;
                        path[length]=0;
                        if (length<4 || path[1]!=':' || path[2]!='\\') return false;
                        unsigned node=0;
                        const unsigned error = files.store.Lookup(path,node);
                        if (error!=2 && error!=3) return false;
                        length=0;
                        ++count;
                    }
                    return false;
                };
                const bool consumed = moved();
                if (data) LocalMemoryApi("GlobalUnlock",&filesBlock);
                LocalMemoryApi("GlobalFree",&filesBlock);
                if (!consumed || !current()) return badFormat;
            }
            const unsigned args[] = {0x42,bytes};
            const unsigned copy = LocalMemoryApi("GlobalAlloc",args);
            const unsigned out = copy ? LocalMemoryApi("GlobalLock",&copy) : 0;
            const bool saved = out && Store(out,value,bytes);
            if (out) LocalMemoryApi("GlobalUnlock",&copy);
            const unsigned old = cur.copies[i];
            if (i==cur.count) ++cur.count;
            cur.formats[i]=fmt.id;
            cur.copies[i]=copy;
            if (!saved || !Store(p,&cur,sizeof cur)) {
                if (copy) LocalMemoryApi("GlobalFree",&copy);
                return noMemory;
            }
            if (old) LocalMemoryApi("GlobalFree",&old);
            if (a[3]) XpExplorerApi("ReleaseStgMedium",a+2);
            return 0;
        }
