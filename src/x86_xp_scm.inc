// SPDX-License-Identifier: GPL-2.0-or-later
// Guest-local ADVAPI32 service queries. Configuration belongs to the selected
// XP SYSTEM control set. Do not contact a service manager or load an image.
#include "xp_scm.h"
#include "xp_nt_profile.h"
#include "xp_luna.h"
#include <string.h>
#include <strings.h>

namespace XpScm {
struct Export { const char *name; unsigned argc; };
inline constexpr Export exports[] = {
    {"OpenSCManagerA", 3}, {"OpenSCManagerW", 3}, {"CloseServiceHandle", 1},
    {"OpenServiceA", 3}, {"OpenServiceW", 3},
    {"QueryServiceStatus", 2}, {"QueryServiceStatusEx", 5},
    {"QueryServiceConfigA", 4}, {"QueryServiceConfigW", 4},
    {"QueryServiceConfig2A", 5}, {"QueryServiceConfig2W", 5},
    {"QueryServiceLockStatusA", 4}, {"QueryServiceLockStatusW", 4},
    {"EnumServicesStatusA", 8}, {"EnumServicesStatusW", 8},
    {"EnumServicesStatusExA", 10}, {"EnumServicesStatusExW", 10},
    {"EnumDependentServicesA", 6}, {"EnumDependentServicesW", 6},
    {"GetServiceDisplayNameA", 4}, {"GetServiceDisplayNameW", 4},
    {"GetServiceKeyNameA", 4}, {"GetServiceKeyNameW", 4},
    // XP's SC.EXE imports these even for plain status queries.
    {"EnumServiceGroupW", 9}, {"QueryServiceObjectSecurity", 5},
    {"ConvertStringSecurityDescriptorToSecurityDescriptorW", 4},
    {"ConvertSecurityDescriptorToStringSecurityDescriptorW", 5},
    // Let clients import their administrative commands, but grant no
    // write handles and reject every mutation, even with a forged handle.
    {"StartServiceA", 3}, {"StartServiceW", 3}, {"ControlService", 3},
    {"CreateServiceA", 13}, {"CreateServiceW", 13}, {"DeleteService", 1},
    {"ChangeServiceConfigA", 11}, {"ChangeServiceConfigW", 11},
    {"ChangeServiceConfig2A", 3}, {"ChangeServiceConfig2W", 3},
    {"SetServiceStatus", 2}, {"SetServiceObjectSecurity", 3},
    {"NotifyBootConfigStatus", 1},
    {"LockServiceDatabase", 1}, {"UnlockServiceDatabase", 1},
};

inline unsigned DependencyBytes(const XpNt::Service &s)
{
    for (unsigned i = 1; i < sizeof s.dependencies; ++i)
        if (!s.dependencies[i - 1] && !s.dependencies[i]) return i + 1;
    return 0;
}

inline bool Valid(const XpNt::Service &s)
{
    return s.name[0] && memchr(s.name, 0, sizeof s.name) && memchr(s.display, 0, sizeof s.display) &&
           memchr(s.group, 0, sizeof s.group) && memchr(s.path, 0, sizeof s.path) &&
           memchr(s.account, 0, sizeof s.account) && DependencyBytes(s);
}

inline const char *Display(const XpNt::Service &s) { return s.display[0] ? s.display : s.name; }

inline bool Running(const XpNt::Service &s)
{
    return XpLuna::enabled && (s.type & 0x30) && !strcasecmp(s.name, "Themes");
}

inline void Status(const XpNt::Service &s, unsigned *out)
{
    // SERVICE_STATUS is the seven-DWORD prefix of SERVICE_STATUS_PROCESS.
    // No guest service process or accepted control exists for a host theme.
    out[0] = s.type;
    out[1] = Running(s) ? 4 : 1; // SERVICE_RUNNING / SERVICE_STOPPED
    out[2] = 0;
    out[3] = out[1] == 1 ? 1077 : 0; // ERROR_SERVICE_NEVER_STARTED
    for (unsigned i = 4; i < 9; ++i) out[i] = 0;
}
}

namespace X86 {
unsigned Application::XpScmImport(const char *dll, const char *name, unsigned)
{
    if (!xp_compatibility || !dll || strcasecmp(dll, "ADVAPI32.DLL") || !name) return 0;
    for (const auto &entry : XpScm::exports) {
        if (strcmp(name, entry.name)) continue;
        if (const unsigned found = FindImport("NEOXP.SCM", name)) return GateBase + 16 * (found - 1);
        return NewImport("NEOXP.SCM", name, entry.argc);
    }
    return 0;
}

unsigned Application::XpScmApi(ApiName name, const unsigned *a)
{
    using XpNt::Service;
    static_assert(sizeof(unsigned) == 4, "XP service structures contain 32-bit pointers");
    constexpr unsigned Denied = 5, BadHandle = 6, Invalid = 87, TooSmall = 122, BadName = 123,
                       BadLevel = 124, MoreData = 234, NoAccess = 998, Missing = 1060, NoDatabase = 1065;
    auto error = [&](unsigned code) { last_error = code; return 0u; };
    if (!xp_compatibility || !name.text || !*name.text) return error(120);
    const bool wide = name.text[strlen(name.text) - 1] == 'W';
    const unsigned unit = wide ? 2 : 1;
    constexpr unsigned capacity = sizeof XpNt::services / sizeof(Service);
    const unsigned count = XpNt::service_count <= capacity ? XpNt::service_count : 0;
    auto access = [&](unsigned p, unsigned bytes, bool writing) {
        return p && bytes && bytes - 1 <= ~p && virtual_memory.Access(p, bytes, writing);
    };
    auto readWord = [&](unsigned p, unsigned &v) { return access(p, 4, false) && Read(p, &v, 4); };
    auto putWord = [&](unsigned p, unsigned v) { return Store(p, &v, 4); };
    auto readName = [&](unsigned p, char (&out)[257]) -> bool {
        if (!p) { last_error = Invalid; return false; }
        for (unsigned i = 0; i < sizeof out; ++i) {
            unsigned short ch = 0;
            if (i * unit > ~p || !access(p + i * unit, unit, false) || !Read(p + i * unit, &ch, unit)) {
                last_error = NoAccess;
                return false;
            }
            const unsigned byte = wide ? AnsiNarrow(ch) : ch;
            if (wide && AnsiWide(byte) != ch) { last_error = 1113; return false; }
            out[i] = char(byte);
            if (!ch) return true;
        }
        last_error = BadName;
        return false;
    };
    // The caller first checks the full output span. Explicit lengths preserve
    // the internal and final NULs in the service's dependency MULTI_SZ.
    auto writeText = [&](unsigned p, const char *s, unsigned length) {
        if (!wide) return Store(p, s, length);
        unsigned short words[128];
        while (length) {
            const unsigned n = length < 128 ? length : 128;
            for (unsigned i = 0; i < n; ++i) words[i] = AnsiWide(static_cast<unsigned char>(s[i]));
            if (!Store(p, words, 2 * n)) return false;
            p += 2 * n;
            s += n;
            length -= n;
        }
        return true;
    };
    auto require = [&](bool manager, unsigned rights) -> XpScm::Handles::Slot * {
        auto *h = xp_scm.Lookup(a[0]);
        if (!h || manager != (h->target == 0) || h->target > count ||
            (h->target && !XpScm::Valid(XpNt::services[h->target - 1]))) {
            last_error = BadHandle;
            return nullptr;
        }
        if ((h->access & rights) != rights) { last_error = Denied; return nullptr; }
        return h;
    };
    auto open = [&](unsigned target, unsigned requested) {
        if (!XpScm::ReadAccess(!target, requested)) return error(Denied);
        const unsigned token = xp_scm.Open(target, requested);
        return token ? token : error(4); // ERROR_TOO_MANY_OPEN_FILES
    };
    switch (name.id) {
    API_CASE("EnumServiceGroupW")
    API_CASE("QueryServiceObjectSecurity")
    API_CASE("ConvertStringSecurityDescriptorToSecurityDescriptorW")
    API_CASE("ConvertSecurityDescriptorToStringSecurityDescriptorW")
        return error(120); // ERROR_CALL_NOT_IMPLEMENTED
    API_CASE("OpenSCManagerA")
    API_CASE("OpenSCManagerW") {
        char text[257];
        if (a[0]) {
            if (!readName(a[0], text)) return 0;
            const char *host = !strncmp(text, "\\\\", 2) ? text + 2 : text;
            if (*host && strcmp(host, ".") && strcasecmp(host, "localhost") &&
                (!XpNt::computer_name[0] || strcasecmp(host, XpNt::computer_name)))
                return error(1722); // RPC_S_SERVER_UNAVAILABLE
        }
        if (a[1] && !readName(a[1], text)) return 0;
        if (!count || (a[1] && strcasecmp(text, "ServicesActive"))) return error(NoDatabase);
        return open(0, a[2]);
    }
    API_CASE("CloseServiceHandle") {
        auto *h = xp_scm.Lookup(a[0]);
        if (!h) return error(BadHandle);
        h->open = false;
        return 1;
    }
    API_CASE("OpenServiceA")
    API_CASE("OpenServiceW")
    API_CASE("GetServiceDisplayNameA")
    API_CASE("GetServiceDisplayNameW")
    API_CASE("GetServiceKeyNameA")
    API_CASE("GetServiceKeyNameW") {
        if (!require(true, XpScm::Connect)) return 0;
        const bool opening = API_IS(name, "OpenServiceA") || API_IS(name, "OpenServiceW");
        const bool key = API_IS(name, "GetServiceKeyNameA") || API_IS(name, "GetServiceKeyNameW");
        char text[257];
        if (!readName(a[1], text)) return 0;
        if (!*text || (!key && strpbrk(text, "\\/"))) return error(BadName);
        unsigned n = 0;
        if (!opening) {
            if (!a[3]) return error(Invalid);
            if (!readWord(a[3], n) || !access(a[3], 4, true)) return error(NoAccess);
            if (n && a[2] && (!access(a[2], unit, true) || !writeText(a[2], "", 1))) return error(NoAccess);
        }
        for (unsigned i = 0; i < count; ++i) {
            const Service &s = XpNt::services[i];
            if (!XpScm::Valid(s) || strcasecmp(text, key ? XpScm::Display(s) : s.name)) continue;
            if (opening) return open(i + 1, a[2]);
            const char *value = key ? s.name : XpScm::Display(s);
            const unsigned length = unsigned(strlen(value));
            if (!putWord(a[3], length)) return error(NoAccess); // characters, excluding the NUL
            if (!a[2] || n <= length) return error(TooSmall);
            if (!access(a[2], unit * (length + 1), true) || !writeText(a[2], value, length + 1))
                return error(NoAccess);
            return 1;
        }
        return error(Missing);
    }
    API_CASE("QueryServiceStatus")
    API_CASE("QueryServiceStatusEx")
    API_CASE("ControlService") {
        const bool ex = API_IS(name, "QueryServiceStatusEx"), control = API_IS(name, "ControlService");
        if (control && a[1] != 4) return error(Denied); // only SERVICE_CONTROL_INTERROGATE
        auto *h = require(false, control ? XpScm::Interrogate : XpScm::QueryStatus);
        if (!h) return 0;
        if (ex && a[1]) return error(BadLevel);
        const unsigned bytes = ex ? 36 : 28, out = ex || control ? a[2] : a[1];
        if (ex) {
            if (!a[4]) return error(Invalid);
            if (!access(a[4], 4, true) || !putWord(a[4], bytes)) return error(NoAccess);
            if (a[3] < bytes) return error(TooSmall);
        }
        if (!out) return error(Invalid);
        unsigned status[9];
        XpScm::Status(XpNt::services[h->target - 1], status);
        if (control && status[1] == 1) return error(1062); // ERROR_SERVICE_NOT_ACTIVE
        return access(out, bytes, true) && Store(out, status, bytes) ? 1 : error(NoAccess);
    }
    API_CASE("QueryServiceConfig2A")
    API_CASE("QueryServiceConfig2W") {
        auto *h = require(false, XpScm::QueryConfig);
        if (!h) return 0;
        if (a[1] != 1) return error(BadLevel); // SERVICE_CONFIG_DESCRIPTION
        if (!a[4]) return error(Invalid);
        const auto &text = XpNt::services[h->target - 1].description;
        if (!memchr(text, 0, sizeof text)) return error(13); // ERROR_INVALID_DATA
        const unsigned chars = *text ? unsigned(strlen(text)) + 1 : 0;
        const unsigned bytes = 4 + unit * chars;
        if (!access(a[4], 4, true) || !putWord(a[4], bytes)) return error(NoAccess);
        if (a[3] < bytes) return error(TooSmall);
        if (!a[2]) return error(Invalid);
        if (!access(a[2], bytes, true) || !putWord(a[2], chars ? a[2] + 4 : 0) ||
            (chars && !writeText(a[2] + 4, text, chars))) return error(NoAccess);
        return 1;
    }
    API_CASE("QueryServiceConfigA")
    API_CASE("QueryServiceConfigW")
    API_CASE("QueryServiceLockStatusA")
    API_CASE("QueryServiceLockStatusW") {
        const bool lock = API_IS(name, "QueryServiceLockStatusA") || API_IS(name, "QueryServiceLockStatusW");
        auto *h = require(lock, lock ? XpScm::QueryLock : XpScm::QueryConfig);
        if (!h) return 0;
        if (!a[3]) return error(Invalid);
        if (!access(a[3], 4, true)) return error(NoAccess);
        if (lock) {
            const unsigned unlocked[3] = {};
            if (!putWord(a[3], sizeof unlocked)) return error(NoAccess);
            if (a[2] < sizeof unlocked) return error(TooSmall);
            if (!a[1]) return error(Invalid);
            return access(a[1], sizeof unlocked, true) && Store(a[1], unlocked, sizeof unlocked)
                     ? 1 : error(NoAccess);
        }
        const Service &s = XpNt::services[h->target - 1];
        // XP's SC.EXE reads all five pointers even when the value is empty.
        // Preserve the two NULs of an empty dependency MULTI_SZ as well.
        unsigned fields[9] = {s.type, s.start, s.error, 0, 0, s.tag, 0, 0, 0};
        const char *strings[] = {s.path, s.group, s.dependencies, s.account, XpScm::Display(s)};
        constexpr unsigned offsets[] = {3, 4, 6, 7, 8};
        unsigned lengths[5] = {}, bytes = sizeof fields;
        for (unsigned i = 0; i < 5; ++i) {
            lengths[i] = i == 2 ? XpScm::DependencyBytes(s) : unsigned(strlen(strings[i])) + 1;
            bytes += unit * lengths[i];
        }
        if (!putWord(a[3], bytes)) return error(NoAccess);
        if (a[2] < bytes) return error(TooSmall);
        if (!a[1]) return error(Invalid);
        if (!access(a[1], bytes, true)) return error(NoAccess);
        unsigned cursor = a[1] + sizeof fields;
        for (unsigned i = 0; i < 5; ++i) {
            fields[offsets[i]] = cursor;
            if (!writeText(cursor, strings[i], lengths[i])) return error(NoAccess);
            cursor += unit * lengths[i];
        }
        return Store(a[1], fields, sizeof fields) ? 1 : error(NoAccess);
    }
    API_CASE("EnumServicesStatusA")
    API_CASE("EnumServicesStatusW")
    API_CASE("EnumServicesStatusExA")
    API_CASE("EnumServicesStatusExW")
    API_CASE("EnumDependentServicesA")
    API_CASE("EnumDependentServicesW") {
        const bool ex = API_IS(name, "EnumServicesStatusExA") || API_IS(name, "EnumServicesStatusExW");
        const bool dependents = API_IS(name, "EnumDependentServicesA") || API_IS(name, "EnumDependentServicesW");
        auto *h = require(!dependents, dependents ? XpScm::EnumerateDependents : XpScm::Enumerate);
        if (!h) return 0;
        if (ex && a[1]) return error(BadLevel);
        const unsigned *p = a + (dependents ? 1 : ex ? 3 : 2);
        const unsigned type = dependents ? 0x13f : p[-1], state = p[0], out = p[1];
        const unsigned size = p[2] < 262144 ? p[2] : 262144;
        const unsigned needed = p[3], returned = p[4], resume = dependents ? 0 : p[5];
        if (!(type & 0x3f) || (type & ~0x13fu) || !state || state > 3 ||
            !needed || !returned || (!out && size)) return error(Invalid);
        if (!access(needed, 4, true) || !access(returned, 4, true)) return error(NoAccess);
        unsigned start = 0;
        if (resume && (!readWord(resume, start) || !access(resume, 4, true))) return error(NoAccess);
        if (start > count) return error(Invalid);
        char group[257];
        if (ex && a[9] && !readName(a[9], group)) return 0;
        auto matches = [&](const Service &s) {
            if (!XpScm::Valid(s) || !(s.type & type & 0x3f) || !(state & (XpScm::Running(s) ? 1 : 2)))
                return false;
            if (ex && a[9] && strcasecmp(group, s.group)) return false;
            if (!dependents) return true;
            for (const char *dep = s.dependencies; *dep; dep += strlen(dep) + 1)
                if (!strcasecmp(dep, XpNt::services[h->target - 1].name)) return true;
            return false;
        };
        // Count the prefix of complete records first. All x86 structures
        // are contiguous, with guest pointers into the string area after it.
        const unsigned row = ex ? 44 : 36;
        unsigned total = 0, used = 0, entries = 0, next = start;
        for (unsigned i = start; i < count; ++i) {
            const Service &s = XpNt::services[i];
            if (!matches(s)) continue;
            total += row + unit * unsigned(strlen(s.name) + strlen(XpScm::Display(s)) + 2);
            if (total <= size) { used = total; ++entries; next = i + 1; }
        }
        if (dependents && used < total) used = entries = 0;
        if (used && !access(out, used, true)) return error(NoAccess);
        unsigned cursor = out + entries * row, record = out;
        for (unsigned i = start; entries && i < next; ++i) {
            const Service &s = XpNt::services[i];
            if (!matches(s)) continue;
            unsigned fields[11];
            const unsigned keyChars = unsigned(strlen(s.name)) + 1;
            const unsigned displayChars = unsigned(strlen(XpScm::Display(s))) + 1;
            fields[0] = cursor;
            fields[1] = cursor + unit * keyChars;
            XpScm::Status(s, fields + 2);
            if (!Store(record, fields, row) || !writeText(fields[0], s.name, keyChars) ||
                !writeText(fields[1], XpScm::Display(s), displayChars)) return error(NoAccess);
            record += row;
            cursor += unit * (keyChars + displayChars);
        }
        if (!putWord(needed, total - used) || !putWord(returned, entries) ||
            (resume && !putWord(resume, used < total ? next : 0))) return error(NoAccess);
        return used < total ? error(MoreData) : 1;
    }
    default: return error(Denied);
    }
}
} // namespace X86
