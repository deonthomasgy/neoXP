// SPDX-License-Identifier: GPL-2.0-or-later
// Freestanding 32-bit guest probe for the installed XP Explorer notification area.
typedef unsigned uint;
#define WINAPI __stdcall
#define API __declspec(dllimport) uint WINAPI
typedef uint (WINAPI *WndProc)(uint,uint,uint,uint);
typedef struct {
    uint style;
    WndProc proc;
    uint classBytes, extra, instance, icon, cursor, brush;
    const char *menu, *name;
} WindowClass;
typedef struct {
    uint size, window, id, flags, callback, icon;
    char tip[64];
} NotifyIconA;
typedef struct {
    uint size, window, id, flags, callback, icon;
    unsigned short tip[64];
} NotifyIconW;
API RegisterClassA(const WindowClass *);
API CreateWindowExA(uint,const char *,const char *,uint,int,int,int,int,uint,uint,uint,uint);
API DefWindowProcA(uint,uint,uint,uint);
API LoadIconA(uint,uint);
API ShowWindow(uint,uint);
API SetWindowTextA(uint,const char *);
API GetMessageA(void *,uint,uint,uint);
API DispatchMessageA(void *);
API Shell_NotifyIconA(uint,NotifyIconA *);
API Shell_NotifyIconW(uint,NotifyIconW *);
API ExitProcess(uint);
static NotifyIconA icon = {sizeof icon,0,42,7,0x8001,0,"Session test"};
static NotifyIconW wide = {sizeof wide,0,42,4,0,0,L"Session test updated"};

static uint WINAPI procedure(uint hwnd,uint message,uint wp,uint lp)
{
    if (message == icon.callback && wp == icon.id) {
        if (lp == 0x202 && Shell_NotifyIconW(1,&wide))
            SetWindowTextA(hwnd,"Updated");
        if (lp == 0x205 && Shell_NotifyIconA(2,&icon)) {
            SetWindowTextA(hwnd,"Removed");
            ShowWindow(hwnd,5);
        }
        return 0;
    }
    // Simulate an application error after the tray client has finished.
    if (message == 0x10) ExitProcess(37);
    return DefWindowProcA(hwnd,message,wp,lp);
}

void mainCRTStartup(void)
{
    static const WindowClass klass = {0,procedure,0,0,0,0,0,0,0,"XpSessionTray"};
    uint msg[8];
    RegisterClassA(&klass);
    wide.window = icon.window = CreateWindowExA(0,klass.name,"Adding",0x00cf0000,100,100,200,100,0,0,0,0);
    icon.icon = LoadIconA(0,32515); // IDI_WARNING, distinct from the tray background
    if (icon.icon && Shell_NotifyIconA(0,&icon))
        SetWindowTextA(icon.window,"Added");
    while (GetMessageA(msg,0,0,0)) DispatchMessageA(msg);
    ExitProcess(0);
}
