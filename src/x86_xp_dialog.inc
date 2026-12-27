// SPDX-License-Identifier: GPL-2.0-or-later
// The Me COMDLG32 contains the shell view and the installed resources.
// Drive the original ANSI picker with a private OPENFILENAMEA structure.
    API_CASE("FindTextW")
    API_CASE("ReplaceTextW")
        if (!XpCompat::Notepad(modules[0].path)) return false;
        ansi = API_IS(name, "FindTextW") ? "FindTextA" : "ReplaceTextA";
        break;
    API_CASE("GetFileTitleW") {
        if (!narrow(a[0], false, ~0u, true)) return false;
        const unsigned title = a[1], capacity = a[2] & 65535;
        if (!title || !capacity || !(a[1] = scratch.Make(capacity))) return false;
        result = Api("GetFileTitleA", a);
        return result || widen(title, a[1], capacity);
    }
    API_CASE("GetOpenFileNameW")
    API_CASE("GetSaveFileNameW") {
        unsigned ofn[19] = {};
        if (!a[0] || !Read(a[0], ofn, sizeof ofn) || (ofn[0] != 76 && ofn[0] != 88)) return false;
        const unsigned flags = ofn[13], file = ofn[7], title = ofn[9];
        // Only single-file local paths are supported. Returning a truncated
        // multi-select list would open the wrong file.
        if (!file || !ofn[8] || ofn[8] > 32768 || ofn[10] > 32768 ||
            (flags & 0x200) || ofn[4]) return false;
        ofn[0] = sizeof ofn;
        // The 9x dialog cannot host an NT-only encoding template or pass an
        // OPENFILENAMEA to a Unicode hook. Keep the application's default.
        ofn[13] &= ~(0x20u | 0x40u | 0x80u | 0x400000u);
        ofn[17] = ofn[18] = 0;
        if (ofn[3]) {
            // A filter is a sequence of label/pattern pairs and two NULs.
            unsigned count = 0;
            bool zero = false;
            for (;;) {
                unsigned short ch = 0;
                if (count >= 32767 || ofn[3] > ~0u - 2 * count - 1 ||
                    !Read(ofn[3] + 2 * count, &ch, 2)) return false;
                ++count;
                if (!ch && zero) break;
                zero = !ch;
            }
            if (!narrow(ofn[3], false, count)) return false;
        }
        if (!narrow(ofn[11], false, ~0u, true) || !narrow(ofn[12]) ||
            !narrow(ofn[15], false, ~0u, true)) return false;
        ofn[7] = scratch.Make(ofn[8]);
        if (!ofn[7]) return false;
        for (unsigned i = 0; i < ofn[8]; ++i) {
            unsigned short w = 0;
            if (file > ~0u - 2 * i - 1 || !Read(file + 2 * i, &w, 2)) return false;
            const unsigned char ch = AnsiNarrow(w);
            if (AnsiWide(ch) != w || !Store(ofn[7] + i, &ch, 1)) return false;
            if (!w) break;
            if (i + 1 == ofn[8]) return false;
        }
        if (title && (!ofn[10] || !(ofn[9] = scratch.Make(ofn[10])))) return false;
        const unsigned frame = scratch.Make(sizeof ofn);
        if (!frame || !Store(frame, ofn, sizeof ofn)) return false;
        const char *target = API_IS(name, "GetOpenFileNameW") ? "GetOpenFileNameA" : "GetSaveFileNameA";
        const unsigned proc = ModuleProcedure(FindModule("COMDLG32.DLL"), target, 0);
        if (!proc) return false;
        result = Call(proc, &frame, 1);
        if (!result) return true; // Cancellation leaves the caller's buffers unchanged.
        unsigned selected = 0, outFlags = 0, offsets = 0;
        if (!Read(frame + 24, &selected, 4) || !Read(frame + 52, &outFlags, 4) || !Read(frame + 56, &offsets, 4))
            return false;
        outFlags = (flags & ~0x401u) | (outFlags & 0x401u); // OFN_READONLY, OFN_EXTENSIONDIFFERENT
        return widen(file, ofn[7], ofn[8]) && (!title || widen(title, ofn[9], ofn[10])) &&
               Store(a[0] + 24, &selected, 4) && Store(a[0] + 52, &outFlags, 4) &&
               Store(a[0] + 56, &offsets, 4);
    }
