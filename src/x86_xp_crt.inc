// SPDX-License-Identifier: GPL-2.0-or-later
// Additional CRT imports used by the installed XP Service Controller.
#include <string>
#include "windows_runtime_locale.h"
#include <vector>
namespace X86
{
unsigned Application::XpCrtImport(const char *dll, const char *name, unsigned)
{
    if (!xp_compatibility || !name || !Same(dll, "MSVCRT.DLL")) return 0;
    // A writable process-local pointer, following __argc at offset 44
    // in the 64-byte CRT data block. The guest startup code assigns it.
    if (!strcmp(name, "__winitenv")) return crt_data + 48;
    struct Entry { const char *name; unsigned count; };
    static constexpr Entry entries[] = {
        {"__wgetmainargs", 5}, {"_XcptFilter", 2}, {"_except_handler3", 4},
        {"wcsncmp", 3}, {"wcscmp", 2}, {"_wcsicmp", 2}, {"wcscpy", 2},
        {"wcslen", 1}, {"_wtol", 1}, {"_wtoi", 1}, {"_strlwr",1}, {"_getche", 0}, {"printf", 1},
        {"wcstoul",3}, {"wcschr",2}, {"wcsncpy",3}, {"_wcsrev",1}, {"iswctype",2},
    };
    for (const auto &entry : entries) {
        if (strcmp(name, entry.name)) continue;
        if (const auto existing = FindImport("NEOXP.CRT", name)) return GateBase + 16 * (existing - 1);
        return NewImport("NEOXP.CRT", name, 0x80000000u | entry.count); // cdecl
    }
    return 0;
}

unsigned Application::XpCrtApi(ApiName name, const unsigned *a)
{
    auto read = [&](unsigned p, void *out, unsigned n) {
        return p && virtual_memory.Access(p, n, false) && Read(p, out, n);
    };
    auto error = [&](unsigned code) { SetCrtErrno(code); return ~0u; };
    switch (name.id) {
    API_CASE("_strlwr") {
        if (a[0] < 0x10000) { SetCrtErrno(22); return 0; }
        return Api("CharLowerA", a);
    }
    API_CASE("__wgetmainargs") {
        if (a[3] || !a[4] || !virtual_memory.Access(a[4], 4, false)) return error(22);
        for (unsigned i = 0; i < 3; ++i)
            if (!a[i] || !virtual_memory.Access(a[i], 4, true)) return error(22);
        // Use the CRT's normal command-line quoting and guest environment.
        // Publish a second, Unicode vector without modifying the ANSI one.
        const auto wideVector = [&](unsigned source) -> unsigned {
            std::vector<unsigned> offsets;
            std::u16string strings;
            for (;;) {
                unsigned address = 0;
                if (offsets.size() > 32768 || !read(source, &address, 4)) return 0;
                if (!address) break;
                source += 4;
                offsets.push_back(unsigned(strings.size() * 2));
                unsigned char ch;
                do {
                    if (strings.size() >= 65536 || !read(address++, &ch, 1)) return 0;
                    strings.push_back(char16_t(AnsiWide(ch)));
                } while (ch);
            }
            const unsigned table = unsigned(offsets.size() + 1) * 4;
            const unsigned bytes = unsigned(strings.size()) * 2;
            const unsigned base = Allocate(table + bytes);
            if (!base) return 0;
            for (auto &offset : offsets) offset += base + table;
            offsets.push_back(0);
            if (!Store(base, offsets.data(), table) || (bytes && !Store(base + table, strings.data(), bytes))) {
                Free(base);
                return 0;
            }
            return base;
        };
        const unsigned temp = Allocate(12);
        if (!temp) return error(12);
        const unsigned args[] = {temp, temp + 4, temp + 8, 0, a[4]};
        if (!ArgumentsApi("__getmainargs", args)) { Free(temp); return error(12); }
        const unsigned argc = Read32(temp), argv = wideVector(Read32(temp + 4));
        const unsigned env = argv ? wideVector(Read32(temp + 8)) : 0;
        Free(temp);
        if (!env) {
            if (argv) Free(argv);
            return error(12);
        }
        Write32(a[0], argc);
        Write32(a[1], argv);
        Write32(a[2], env);
        return 0;
    }
    API_CASE("wcschr") return KernelOrdinalsBApi(113,a);
    API_CASE("wcsncpy") return KernelOrdinalsBApi(116,a);
    API_CASE("_wcsrev") {
        std::vector<unsigned short> words;
        unsigned short ch;
        while (words.size()<32768 && read(a[0]+unsigned(2*words.size()),&ch,2)) {
            if (!ch) {
                for (unsigned i=0; i<words.size()/2; ++i)
                    std::swap(words[i],words[words.size()-1-i]);
                if (!words.empty() && !Store(a[0],words.data(),unsigned(words.size()*2))) return error(22);
                return a[0];
            }
            words.push_back(ch);
        }
        return error(22);
    }
    API_CASE("iswctype") {
        const unsigned c = a[0] & 65535;
        if (c >= 256) return 0;
        return a[1] & OriginalSystemWideType[c+1];
    }
    API_CASE("wcstoul") {
        unsigned base = a[2], pos = a[0], value = 0;
        if (!pos || base == 1 || base > 36 || (a[1] && !virtual_memory.Access(a[1],4,true))) {
            SetCrtErrno(22); return 0;
        }
        auto get = [&](unsigned p) {
            unsigned short c = 0;
            return p >= a[0] && p - a[0] < 65536 && read(p,&c,2) ? unsigned(c) : 0u;
        };
        auto digit = [](unsigned c) {
            if (c >= '0' && c <= '9') return c-'0';
            c |= 32;
            return c >= 'a' && c <= 'z' ? c-'a'+10 : 36u;
        };
        unsigned ch;
        while ((ch = get(pos)) == ' ' || (ch >= 9 && ch <= 13)) pos += 2;
        const bool negative = ch == '-';
        if (negative || ch == '+') pos += 2;
        if ((!base || base == 16) && get(pos) == '0' && (get(pos+2)|32) == 'x' && digit(get(pos+4)) < 16)
            base=16, pos+=4;
        if (!base) base = get(pos) == '0' ? 8 : 10;
        const unsigned start = pos;
        bool overflow = false;
        for (; (ch=digit(get(pos))) < base; pos+=2) {
            overflow |= value > (~0u - ch) / base;
            value = value * base + ch;
        }
        if (a[1]) Write32(a[1],pos == start ? a[0] : pos);
        if (overflow) return error(34);
        return negative ? 0u-value : value;
    }
    API_CASE("wcslen") return WideStringApi("lstrlenW", a);
    API_CASE("wcscpy") return WideStringApi("lstrcpyW", a);
    API_CASE("_wcsicmp")
    API_CASE("wcsncmp")
    API_CASE("wcscmp") {
        // SC runs in the C locale. Compare UTF-16 code units, folding
        // only the ASCII capital letters for case-insensitive switches.
        const bool fold = API_IS(name, "_wcsicmp");
        const unsigned count = API_IS(name, "wcsncmp") ? a[2] : ~0u;
        unsigned left = a[0], right = a[1];
        for (unsigned i = 0; i < count; ++i, left += 2, right += 2) {
            unsigned short x, y;
            if (!read(left, &x, 2) || !read(right, &y, 2)) return error(22);
            if (fold && x >= 'A' && x <= 'Z') x += 'a' - 'A';
            if (fold && y >= 'A' && y <= 'Z') y += 'a' - 'A';
            if (x != y) return x < y ? ~0u : 1;
            if (!x) break;
        }
        return 0;
    }
    API_CASE("_wtoi")
    API_CASE("_wtol") {
        unsigned at = a[0], value = 0;
        unsigned short ch = 0;
        auto next = [&] { bool ok = read(at, &ch, 2); at += 2; return ok; };
        do { if (!next()) return error(22); } while (ch == ' ' || (ch >= 9 && ch <= 13));
        const bool negative = ch == '-';
        if ((negative || ch == '+') && !next()) return error(22);
        const unsigned limit = negative ? 0x80000000u : 0x7fffffffu;
        while (ch >= '0' && ch <= '9') {
            const unsigned digit = ch - '0';
            if (value > (limit - digit) / 10) { SetCrtErrno(34); return limit; }
            value = value * 10 + digit;
            if (!next()) return error(22);
        }
        return negative ? 0u - value : value;
    }
    API_CASE("printf") {
        // The same guest formatter as _vsnprintf, then the process's own
        // stdout handle. This also supports the shell's redirected output.
        if (!a[0] || !virtual_memory.Access(a[0], 1, false)) return error(22);
        constexpr unsigned limit = 16384;
        const unsigned temp = Allocate(limit * 2 + 4);
        if (!temp) return error(12);
        const unsigned args[] = {temp, limit, a[0], Register(Reg::Esp) + 8};
        const unsigned count = CrtOutputApi("_vsnprintf", args);
        if (count >= limit) { Free(temp); return error(34); }
        std::string text(count, '\0');
        if (count && !Read(temp, text.data(), count)) { Free(temp); return error(22); }
        std::string output;
        for (char c : text) {
            if (c == '\n') output.push_back('\r');
            output.push_back(c);
        }
        const unsigned size = unsigned(output.size());
        const unsigned write[] = {standard_handles[1], temp, size, temp + 2 * limit, 0};
        const bool ok = !size || (Store(temp, output.data(), size) && Api("WriteFile", write) &&
                                  Read32(write[3]) == size);
        Free(temp);
        return ok ? count : error(5);
    }
    API_CASE("_getche") {
        // Read one echoed guest keystroke. Restore the caller's input mode.
        const unsigned temp = Allocate(12);
        if (!temp) return error(12);
        const unsigned input[] = {standard_handles[0], temp + 4, 1, temp + 8, 0};
        unsigned mode[] = {input[0], temp};
        if (!ConsoleApi("GetConsoleMode", mode)) { Free(temp); return error(9); }
        const unsigned previous = Read32(temp);
        mode[1] = (previous & ~2u) | 4u;
        const bool ok = ConsoleApi("SetConsoleMode", mode) && ConsoleApi("ReadConsoleA", input) &&
                        Read32(input[3]) == 1;
        mode[1] = previous;
        ConsoleApi("SetConsoleMode", mode);
        const unsigned value = ok ? Read32(input[1]) & 255 : ~0u;
        Free(temp);
        return value;
    }
    // Leave unhandled exceptions to the guest's outer dispatcher.
    API_CASE("_XcptFilter") return 0; // EXCEPTION_CONTINUE_SEARCH
    API_CASE("_except_handler3") return 1; // ExceptionContinueSearch
    default: return error(22);
    }
}
}
