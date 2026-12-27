// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the production guest ABI using synthetic service records and guest
// memory. An optional offline SYSTEM hive exercises the importer as well.
#include "api_name.h"
#include "host_xp_registry.h"
#include "xp_scm.h"
#include <cassert>
#include <cstring>
#include <initializer_list>
#include <type_traits>

namespace X86 {
struct Application {
    static constexpr unsigned GateBase = 0x70000000;
    bool xp_compatibility = true;
    unsigned last_error = 0, argc = 0;
    const char *last_import = nullptr;
    XpScm::Handles xp_scm{};
    struct Memory {
        unsigned char bytes[65536] = {};
        bool Access(unsigned p, unsigned n, bool write)
        {
            return p >= (write ? 0x100u : 1u) && p < sizeof bytes && n <= sizeof bytes - p;
        }
    } virtual_memory;
    bool Read(unsigned p, void *s, unsigned n)
    {
        assert(virtual_memory.Access(p, n, false));
        memcpy(s, virtual_memory.bytes + p, n);
        return true;
    }
    bool Store(unsigned p, const void *s, unsigned n)
    {
        assert(virtual_memory.Access(p, n, true));
        memcpy(virtual_memory.bytes + p, s, n);
        return true;
    }
    unsigned AnsiNarrow(unsigned c) { return c == 0x20ac ? 128 : c <= 255 ? c : '?'; }
    unsigned AnsiWide(unsigned c) { return c == 128 ? 0x20ac : c; }
    unsigned FindImport(const char *dll, const char *name)
    {
        assert(!strcmp(dll, "NEOXP.SCM"));
        return last_import && !strcmp(last_import, name) ? 3 : 0;
    }
    unsigned NewImport(const char *dll, const char *name, unsigned count)
    {
        assert(!strcmp(dll, "NEOXP.SCM"));
        argc = count;
        last_import = name;
        return GateBase + 32;
    }
    unsigned XpScmImport(const char *, const char *, unsigned);
    unsigned XpScmApi(ApiName, const unsigned *);
    unsigned call(const char *name, std::initializer_list<unsigned> input)
    {
        unsigned args[16] = {};
        assert(input.size() <= 16);
        unsigned i = 0;
        for (unsigned v : input) args[i++] = v;
        last_error = 0;
        return XpScmApi(name, args);
    }
    unsigned word(unsigned p) { unsigned v; Read(p, &v, 4); return v; }
    void set(unsigned p, unsigned v) { Store(p, &v, 4); }
    template<class T, unsigned N> void text(unsigned p, const T (&s)[N]) { Store(p, s, sizeof s); }
    template<class T, unsigned N> bool matches(unsigned p, const T (&s)[N])
    {
        return virtual_memory.Access(p, sizeof s, false) && !memcmp(virtual_memory.bytes + p, s, sizeof s);
    }
};
}
#include "x86_xp_scm.inc"

static void imported(const char *file)
{
    FILE *input = fopen(file, "rb");
    assert(input && fseek(input, 0, SEEK_END) == 0);
    const long size = ftell(input);
    assert(size > 0 && size <= 64 * 1024 * 1024 && fseek(input, 0, SEEK_SET) == 0);
    HostXpRegistry::Bytes bytes(size);
    assert(fread(bytes.data(), 1, bytes.size(), input) == bytes.size() && !fclose(input));
    XpNt::Profile profile{};
    HostXpRegistry::System(bytes, profile);
    assert(XpNt::service_count);
    X86::Application app;
    XpLuna::enabled = true;
    const unsigned manager = app.call("OpenSCManagerW", {0, 0, 5});
    assert(manager);
    unsigned total = 0, pages = 0, active = 0;
    constexpr unsigned needed = 0x100, returned = 0x104, resume = 0x108, rows = 0x1000;
    do {
        const bool done = app.call("EnumServicesStatusExW", {manager, 0, 0x13f, 3,
                                   rows, 4096, needed, returned, resume, 0}) != 0;
        assert(done || (app.last_error == 234 && app.word(needed) && app.word(resume)));
        assert(app.word(returned) && ++pages <= XpNt::service_count);
        for (unsigned i = 0; i < app.word(returned); ++i) {
            const unsigned row = rows + 44 * i;
            const unsigned h = app.call("OpenServiceW", {manager, app.word(row), 5});
            assert(h && app.call("QueryServiceStatus", {h, 0x3000}));
            assert(!memcmp(app.virtual_memory.bytes + row + 8, app.virtual_memory.bytes + 0x3000, 28));
            assert(app.call("QueryServiceConfigW", {h, 0x4000, 8192, 0x3000}));
            assert(app.word(0x4000) == app.word(row + 8) && app.word(0x3000) <= 8192);
            for (unsigned offset : {12, 16, 24, 28, 32}) {
                const unsigned pointer = app.word(0x4000 + offset);
                assert(pointer >= 0x4000 + 36 && pointer <= 0x4000 + app.word(0x3000) - 2);
            }
            if (!XpNt::services[total].dependencies[0]) assert(app.matches(app.word(0x4018), u"\0"));
            assert(app.call("QueryServiceConfig2W", {h, 1, 0x4000, 8192, 0x3000}));
            const char *description = XpNt::services[total].description;
            assert(app.word(0x4000) == (*description ? 0x4004u : 0u));
            assert(app.word(0x3000) == 4 + (*description ? 2 * (strlen(description) + 1) : 0));
            if (app.word(row + 12) == 4) {
                ++active;
                assert(XpScm::Running(XpNt::services[total]));
            }
            assert(app.call("CloseServiceHandle", {h}));
            ++total;
        }
        if (done) break;
    } while (true);
    assert(total == XpNt::service_count && active <= 1 && !app.word(resume));
    assert(app.call("CloseServiceHandle", {manager}));
    // Never print private registry values from a supplied profile.
    printf("PASS %u imported services and drivers, %u pages, %u active guest themes\n", total, pages, active);
}

int main(int argc, char **argv)
{
    if (argc == 2) { imported(argv[1]); return 0; }
    static_assert(std::is_trivial<XpScm::Handles>::value);
    X86::Application app;
    auto checkError = [&](unsigned code, const char *api, std::initializer_list<unsigned> args) {
        assert(!app.call(api, args) && app.last_error == code);
    };
    constexpr unsigned size = 0x100, returned = 0x104, resume = 0x108, out = 0x2000;
    constexpr unsigned access = 0x80000000u; // GENERIC_READ

    app.xp_compatibility = false;
    assert(!app.XpScmImport("ADVAPI32.DLL", "OpenServiceA", 0));
    app.xp_compatibility = true;
    assert(!app.XpScmImport("KERNEL32.DLL", "OpenServiceA", 0));
    assert(!app.XpScmImport("ADVAPI32.DLL", nullptr, 1));
    assert(!app.XpScmImport("ADVAPI32.DLL", "Unrelated", 0));
    for (const auto &entry : XpScm::exports) {
        assert(app.XpScmImport("advapi32.dll", entry.name, 0) == app.GateBase + 32);
        assert(app.argc == entry.argc);
        app.argc = 0;
        assert(app.XpScmImport("ADVAPI32.DLL", entry.name, 0) == app.GateBase + 32 && !app.argc);
    }
    checkError(1065, "OpenSCManagerW", {0, 0, access});
    strcpy(XpNt::computer_name, "XP-TEST");
    XpNt::services[0] = {"Themes", "Visual Themes", "system32\\theme.exe", "Desktop",
                         "LocalSystem", "DriverA\0+Example\0", 0x20, 2, 1, 22, "Style \x80"};
    XpNt::services[1] = {"Fixture", "Demo \x80", "C:\\sample.exe", "Desktop",
                         "LocalSystem", "Themes\0DriverA\0", 0x10, 3, 1, 0, ""};
    XpNt::services[2] = {"DriverA", "Test driver", "driver.sys", "Boot",
                         "", "", 1, 0, 1, 1, ""};
    XpNt::services[3] = {"Interactive", "", "demo.exe", "", "", "", 0x110, 4, 0, 0, ""};
    XpNt::service_count = 4;
    app.text(0x400, u"\\\\xp-test");
    app.text(0x440, u"ServicesActive");
    app.text(0x480, "Remote");
    app.text(0x4c0, "ServicesFailed");
    app.text(0x500, "tHeMeS");
    app.text(0x540, u"Fixture");
    app.text(0x580, "absent");
    app.text(0x5c0, "bad/name");
    app.text(0x600, u"Desktop");
    app.text(0x640, u"");
    app.text(0x680, u"Demo \u20ac");
    app.text(0x6c0, u"\u4e16");
    app.text(0x700, "Interactive");
    checkError(1722, "OpenSCManagerA", {0x480, 0, 1});
    checkError(1065, "OpenSCManagerA", {0, 0x4c0, 1});
    checkError(5, "OpenSCManagerA", {0, 0, 0xf003f});
    checkError(998, "OpenSCManagerW", {~0u, 0, 1});
    const unsigned manager = app.call("OpenSCManagerW", {0x400, 0x440, access});
    const unsigned minimal = app.call("OpenSCManagerA", {0, 0, 0});
    assert(manager && minimal && manager != minimal);
    checkError(5, "EnumServicesStatusA", {minimal, 0x30, 3, 0, 0, size, returned, 0});
    checkError(5, "OpenServiceA", {manager, 0x500, 0x10});
    checkError(1060, "OpenServiceA", {manager, 0x580, 4});
    checkError(123, "OpenServiceA", {manager, 0x5c0, 4});
    checkError(1113, "OpenServiceW", {manager, 0x6c0, 4});
    const unsigned themes = app.call("OpenServiceA", {minimal, 0x500, access});
    const unsigned fixture = app.call("OpenServiceW", {manager, 0x540, 4});
    assert(themes && fixture && themes != fixture);
    checkError(6, "OpenServiceA", {themes, 0x500, 1});
    checkError(6, "QueryServiceStatus", {manager, out});
    checkError(5, "QueryServiceConfigA", {fixture, 0, 0, size});
    checkError(998, "QueryServiceStatus", {themes, 1}); // read-only page
    checkError(998, "QueryServiceStatus", {themes, 65535});
    checkError(124, "QueryServiceStatusEx", {themes, 1, out, 36, size});
    checkError(122, "QueryServiceStatusEx", {themes, 0, 0, 0, size});
    assert(app.word(size) == 36);
    assert(app.call("QueryServiceStatus", {themes, out}));
    assert(app.word(out) == 0x20 && app.word(out + 4) == 1 && app.word(out + 12) == 1077);
    XpLuna::enabled = true;
    assert(app.call("QueryServiceStatusEx", {themes, 0, out, 36, size}));
    assert(app.word(out + 4) == 4 && !app.word(out + 8) && !app.word(out + 28));
    assert(app.call("QueryServiceStatus", {fixture, out}) && app.word(out + 4) == 1);
    assert(app.call("ControlService", {themes, 4, out}) && app.word(out + 4) == 4);
    for (const char *op : {"StartServiceW", "DeleteService", "CreateServiceA", "ChangeServiceConfigW",
                           "SetServiceStatus", "SetServiceObjectSecurity", "ControlService", "NotifyBootConfigStatus"})
        checkError(5, op, {themes, 1, out});
    for (const char *op : {"EnumServiceGroupW", "QueryServiceObjectSecurity",
                           "ConvertStringSecurityDescriptorToSecurityDescriptorW",
                           "ConvertSecurityDescriptorToStringSecurityDescriptorW"})
        checkError(120, op, {themes, 1, out});
    assert(XpLuna::enabled && XpNt::service_count == 4 && XpNt::services[0].start == 2);

    checkError(122, "QueryServiceConfigW", {themes, 0, 0, size});
    const unsigned wideBytes = app.word(size);
    assert(wideBytes > 36 && wideBytes < 8192);
    app.set(out, 0xdeadbeef);
    checkError(122, "QueryServiceConfigW", {themes, out, wideBytes - 1, size});
    assert(app.word(out) == 0xdeadbeef);
    app.set(out + wideBytes, 0xfeedface);
    assert(app.call("QueryServiceConfigW", {themes, out, wideBytes, size}));
    assert(app.word(out) == 0x20 && app.word(out + 4) == 2 && app.word(out + 8) == 1);
    assert(app.matches(app.word(out + 12), u"system32\\theme.exe"));
    assert(app.matches(app.word(out + 16), u"Desktop") && app.word(out + 20) == 22);
    assert(app.matches(app.word(out + 24), u"DriverA\0+Example\0"));
    assert(app.matches(app.word(out + 28), u"LocalSystem"));
    assert(app.matches(app.word(out + 32), u"Visual Themes"));
    assert(app.word(out + wideBytes) == 0xfeedface);
    assert(app.call("QueryServiceConfigA", {themes, out, wideBytes, size}));
    assert(app.word(size) == 36 + (wideBytes - 36) / 2);
    assert(app.matches(app.word(out + 24), "DriverA\0+Example\0"));
    assert(app.call("QueryServiceLockStatusW", {manager, out, 12, size}) && !app.word(out));
    checkError(5, "QueryServiceConfig2W", {fixture, 1, 0, 0, size});
    checkError(124, "QueryServiceConfig2W", {themes, 2, 0, 0, size});
    checkError(122, "QueryServiceConfig2W", {themes, 1, 0, 0, size});
    assert(app.word(size) == 4 + sizeof(u"Style \u20ac"));
    checkError(998, "QueryServiceConfig2W", {themes, 1, 65535, app.word(size), size});
    assert(app.call("QueryServiceConfig2W", {themes, 1, out, app.word(size), size}));
    assert(app.word(out) == out + 4 && app.matches(out + 4, u"Style \u20ac"));
    assert(app.call("QueryServiceConfig2A", {themes, 1, out, app.word(size), size}));
    assert(app.word(size) == 4 + sizeof("Style \x80") && app.matches(out + 4, "Style \x80"));
    const unsigned empty = app.call("OpenServiceW", {manager, 0x540, 1});
    assert(empty && app.call("QueryServiceConfig2W", {empty, 1, out, 4, size}));
    assert(!app.word(out) && app.word(size) == 4);
    auto &desc = XpNt::services[1].description;
    memset(desc, 't', sizeof desc);
    checkError(13, "QueryServiceConfig2W", {empty, 1, out, 4096, size});
    desc[sizeof desc - 1] = 0;
    assert(app.call("QueryServiceConfig2W", {empty, 1, out, 4096, size}));
    assert(app.word(size) == 4 + 2 * sizeof desc && app.matches(out + app.word(size) - 2, u""));
    assert(app.call("CloseServiceHandle", {empty}));
    const unsigned interactive = app.call("OpenServiceA", {manager, 0x700, 1});
    assert(interactive && app.call("QueryServiceConfigW", {interactive, out, 512, size}));
    assert(app.matches(app.word(out + 16), u"") && app.matches(app.word(out + 24), u"\0"));
    assert(app.matches(app.word(out + 28), u"") && app.matches(app.word(out + 32), u"Interactive"));
    assert(app.word(out + 28) == app.word(out + 24) + 4);
    assert(app.call("QueryServiceConfigA", {interactive, out, 512, size}));
    assert(app.matches(app.word(out + 16), "") && app.matches(app.word(out + 24), "\0"));
    assert(app.word(out + 28) == app.word(out + 24) + 2);
    assert(app.call("CloseServiceHandle", {interactive}));

    app.set(size, 0);
    checkError(122, "GetServiceDisplayNameA", {manager, 0x500, 0, size});
    assert(app.word(size) == 13);
    checkError(122, "GetServiceDisplayNameA", {manager, 0x500, out, size});
    assert(app.matches(out, ""));
    app.set(size, 14);
    assert(app.call("GetServiceDisplayNameA", {manager, 0x500, out, size}));
    assert(app.matches(out, "Visual Themes") && app.word(size) == 13);
    assert(app.call("GetServiceKeyNameW", {manager, 0x680, out, size}));
    assert(app.matches(out, u"Fixture") && app.word(size) == 7);

    // Pagination must return contiguous records and guest pointers into
    // the same buffer. The next page contains only the remaining entries.
    checkError(234, "EnumServicesStatusA", {manager, 0x30, 3, 0, 0, size, returned, resume});
    const unsigned total = app.word(size), first = 36 + sizeof("Themes") + sizeof("Visual Themes");
    assert(total > first && !app.word(returned) && !app.word(resume));
    checkError(234, "EnumServicesStatusA", {manager, 0x30, 3, out, first, size, returned, resume});
    assert(app.word(returned) == 1 && app.word(resume) == 1 && app.word(size) == total - first);
    assert(app.matches(app.word(out), "Themes") && app.word(out + 12) == 4);
    assert(app.call("EnumServicesStatusA", {manager, 0x30, 3, out, total - first, size, returned, resume}));
    assert(app.word(returned) == 2 && !app.word(resume) && !app.word(size));
    assert(app.word(out) == out + 72 && app.matches(app.word(out), "Fixture"));
    assert(app.matches(app.word(out + 36 + 4), "Interactive"));
    assert(app.call("EnumServicesStatusExW", {manager, 0, 0x13f, 3, out, 1024, size, returned, 0, 0x600}));
    assert(app.word(returned) == 2 && app.word(out) == out + 88 && app.matches(app.word(out), u"Themes"));
    assert(!app.word(out + 36) && app.matches(app.word(out + 44 + 4), u"Demo \u20ac"));
    assert(app.call("EnumServicesStatusExW", {manager, 0, 0x30, 2, out, 1024, size, returned, 0, 0x640}));
    assert(app.word(returned) == 1 && app.matches(app.word(out), u"Interactive"));
    assert(app.call("EnumServicesStatusW", {manager, 0x0b, 2, out, 512, size, returned, 0}));
    assert(app.word(returned) == 1 && app.matches(app.word(out), u"DriverA"));
    assert(app.call("EnumServicesStatusW", {manager, 0x30, 1, out, 512, size, returned, 0}));
    assert(app.word(returned) == 1 && app.matches(app.word(out), u"Themes"));
    assert(app.call("EnumDependentServicesA", {themes, 3, out, 512, size, returned}));
    assert(app.word(returned) == 1 && app.matches(app.word(out), "Fixture"));
    checkError(124, "EnumServicesStatusExA", {manager, 1, 0x30, 3, out, 512, size, returned, 0, 0});
    checkError(87, "EnumServicesStatusA", {manager, 0, 3, out, 512, size, returned, 0});
    checkError(87, "EnumServicesStatusA", {manager, 0x30, 4, out, 512, size, returned, 0});
    checkError(998, "EnumServicesStatusA", {manager, 0x30, 3, ~7u, 512, size, returned, 0});
    app.set(resume, 50);
    checkError(87, "EnumServicesStatusA", {manager, 0x30, 3, out, 512, size, returned, resume});
    XpLuna::enabled = false;
    assert(app.call("EnumServicesStatusW", {manager, 0x30, 1, 0, 0, size, returned, 0}));
    assert(!app.word(returned) && !app.word(size));

    assert(app.call("CloseServiceHandle", {minimal}));
    assert(app.call("QueryServiceStatus", {themes, out})); // manager and service handles are independent
    const unsigned reopened = app.call("OpenSCManagerA", {0, 0, 1});
    assert(reopened && reopened != minimal);
    checkError(6, "CloseServiceHandle", {minimal});
    checkError(6, "CloseServiceHandle", {reopened ^ 0x01000000});
    assert(app.call("CloseServiceHandle", {themes}));
    checkError(6, "QueryServiceStatus", {themes, out});
    X86::Application another;
    assert(!another.call("CloseServiceHandle", {manager}) && another.last_error == 6);
    for (unsigned i = 0; i < 256; ++i) assert(another.call("OpenSCManagerA", {0, 0, 1}));
    assert(!another.call("OpenSCManagerA", {0, 0, 1}) && another.last_error == 4);
}
