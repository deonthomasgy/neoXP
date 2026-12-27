// SPDX-License-Identifier: GPL-2.0-or-later
// Tiny XP client, built without a CRT. Only aggregate results leave the guest.
typedef unsigned U;
typedef unsigned short W;
#define API(dll,ret,name,args) __declspec(dllimport) ret __stdcall name args
API(KERNEL32,U,GetLastError,(void));
API(KERNEL32,U,GetVersion,(void));
API(KERNEL32,U,GetVersionExA,(void *));
API(KERNEL32,U,GetVersionExW,(void *));
API(KERNEL32,U,VirtualQuery,(const volatile void *,void *,U));
API(KERNEL32,void,Sleep,(U));
API(KERNEL32,U,GetSystemDirectoryA,(char *,U));
API(KERNEL32,U,GetModuleHandleA,(const char *));
API(KERNEL32,U,GetProcAddress,(U,const char *));
API(KERNEL32,U,CreateFileA,(const char *,U,U,void *,U,U,U));
API(KERNEL32,U,WriteFile,(U,const void *,U,U *,void *));
API(KERNEL32,U,CloseHandle,(U));
API(KERNEL32,void,ExitProcess,(U));
API(ADVAPI32,U,OpenSCManagerW,(const W *,const W *,U));
API(ADVAPI32,U,OpenServiceA,(U,const char *,U));
API(ADVAPI32,U,QueryServiceStatusEx,(U,U,void *,U,U *));
API(ADVAPI32,U,QueryServiceConfigW,(U,void *,U,U *));
API(ADVAPI32,U,EnumServicesStatusExW,(U,U,U,U,void *,U,U *,U *,U *,const W *));
API(ADVAPI32,U,CloseServiceHandle,(U));

typedef U (__stdcall *QueryConfig2)(U, U, void *, U, U *);
static U rows[512], config[2048];
static struct {
    U failure, error, services, pages, active, themes, description, version;
} report;

static int isThemes(const W *name)
{
    const char *expected = "themes";
    while (*expected)
        if ((*name++ | 32) != *expected++) return 0;
    return !*name;
}

#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (0)
static U query(void)
{
    U status[9], needed = 0, returned = 0, resume = 0, matches = 0;
    report.version = GetVersion();
    if (!(report.version & 0x80000000u)) {
        U version[71];
        char directory[260];
        const char expected[] = "C:\\WINDOWS\\system32";
        version[0] = 156;
        CHECK(GetVersionExA(version) && version[1] == 5 && version[2] == 1 &&
              version[3] == 2600 && version[4] == 2 && version[37] == 3);
        version[0] = sizeof version;
        CHECK(GetVersionExW(version) && version[1] == 5 && version[2] == 1 &&
              version[3] == 2600 && version[4] == 2 && version[69] == 3);
        CHECK(GetSystemDirectoryA(directory,sizeof directory) == sizeof expected - 1);
        for (U i = 0; i < sizeof expected; ++i) CHECK(directory[i] == expected[i]);
        // XP applications can read OS details and clocks directly via
        // KUSER_SHARED_DATA, without ever calling the matching APIs.
        const volatile U *shared = (const volatile U *)0x7ffe0000u;
        U memory[7] = {0};
        CHECK(VirtualQuery(shared, memory, sizeof memory) == sizeof memory);
        CHECK(memory[0] == 0x7ffe0000u && memory[4] == 0x1000 && memory[5] == 2);
        CHECK(shared[0x26c/4] == version[1] && shared[0x270/4] == version[2]);
        CHECK(shared[0x264/4] == 1 && (shared[0x268/4] & 1));
        const volatile W *root = (const volatile W *)(shared + 0x30/4);
        for (U i = 0; i < 10; ++i) CHECK(root[i] == (U)expected[i]);
        CHECK(!root[10]);
        U tick = shared[0];
        Sleep(100);
        CHECK(shared[0] != tick && shared[6] && shared[6] == shared[7]);
    }
    U manager = OpenSCManagerW(0, 0, 5); // CONNECT | ENUMERATE_SERVICE
    CHECK(manager);
    U service = OpenServiceA(manager, "Themes", 5); // QUERY_CONFIG | QUERY_STATUS
    CHECK(service);
    CHECK(!OpenServiceA(manager, "Themes", 0x10) && GetLastError() == 5); // no START rights
    CHECK(QueryServiceStatusEx(service, 0, status, sizeof status, &needed));
    report.themes = status[1];
    CHECK((status[0] & 0x30) && (report.themes == 1 || report.themes == 4));
    CHECK(!QueryServiceConfigW(service, 0, 0, &needed) && GetLastError() == 122);
    CHECK(needed >= 36 && needed <= sizeof config);
    CHECK(QueryServiceConfigW(service, config, needed, &needed));
    CHECK(config[0] == status[0] && config[3] && config[4] && config[6] && config[7] && config[8]);
    CHECK(*(const W *)config[8]);
    const W *dependencies = (const W *)config[6];
    CHECK(*dependencies || !dependencies[1]);
    QueryConfig2 query2 = (QueryConfig2)GetProcAddress(GetModuleHandleA("ADVAPI32.DLL"), "QueryServiceConfig2W");
    CHECK(query2 && query2(service, 1, config, sizeof config, &needed));
    report.description = config[0] && *(const W *)config[0];

    for (;;) {
        U done = EnumServicesStatusExW(manager, 0, 0x30, 3, rows, sizeof rows,
                                       &needed, &returned, &resume, 0);
        CHECK(done || (GetLastError() == 234 && resume && needed));
        CHECK(returned && returned <= sizeof rows / 44 && ++report.pages <= 1024);
        for (U i = 0; i < returned; ++i) {
            const U *row = rows + 11 * i;
            CHECK(row[0] && row[1] && (row[2] & 0x30));
            ++report.services;
            if (row[3] == 4) ++report.active;
            if (isThemes((const W *)row[0])) {
                ++matches;
                CHECK(row[3] == report.themes);
            } else CHECK(row[3] == 1);
        }
        if (done) break;
    }
    CHECK(matches == 1 && !resume && !needed);
    CHECK(CloseServiceHandle(manager) && CloseServiceHandle(service));
    CHECK(!CloseServiceHandle(service) && GetLastError() == 6);
    return 0;
}

void mainCRTStartup(void)
{
    report.failure = query();
    if (report.failure) report.error = GetLastError();
    U written = 0;
    U file = CreateFileA("C:\\scmtest.bin", 0x40000000, 0, 0, 1, 0x80, 0);
    if (file == ~0u || !WriteFile(file, &report, sizeof report, &written, 0) ||
        written != sizeof report || !CloseHandle(file)) ExitProcess(255);
    ExitProcess(report.failure);
}
