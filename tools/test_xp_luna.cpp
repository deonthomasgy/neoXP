// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic strips and guest commands only. No installed Windows resources.
#include "xp_luna_panel.h"
#include "xp_luna_sizes.h"
#include "xp_font_sizes.h"
#include "x86_xp_compat.h"
#include "host_xp_luna.h"
#include <cassert>

using namespace XpLuna;

int main()
{
    const unsigned char normal[] = "NormalSize", large[] = "largefonts", extra[] = "ExtraLargeFonts";
    assert(!SavedSize(nullptr, 0) && !SavedSize(normal, sizeof normal));
    assert(SavedSize(large, sizeof large) == 1 && SavedSize(extra, sizeof extra) == 2);
    assert(!SavedSize(large, sizeof large-1) && !SavedSize(extra, sizeof extra-1));
    for (unsigned index=0; index<6; ++index) {
        assert(XpLuna::sizes[0].points[index]==XpLuna::fonts[index].points);
        assert(XpLuna::sizes[1].points[index] > XpLuna::sizes[0].points[index]);
        assert(XpLuna::sizes[2].points[index] >= XpLuna::sizes[1].points[index]);
    }
    const auto sizes = XpDisplay::FontSizes(
        "[Version]\r\nUnrelated = 144\r\n[FONT SIZES]\r\n%sm% = 96\r\n%lg%=120 ; comment\r\n"
        "Zero=0\nNegative=-96\nMalformed=120px\nOverflow=4294967392\n"
        "[Strings]\r\nSM = \"Small Fonts\"\r\nlg = Large Fonts");
    assert(sizes.size()==2 && sizes[0].label=="Small Fonts" && sizes[0].dpi==96);
    assert(sizes[1].label=="Large Fonts" && sizes[1].dpi==120);
    assert(XpDisplay::FontSizes("[Strings]\nsize=96").empty());
    assert(XpDisplay::FontSizes(std::string("[Font Sizes]\nx=96")+'\0'+"x").empty());
    assert(!XpDisplay::ValidDpi(95) && XpDisplay::ValidDpi(480) && !XpDisplay::ValidDpi(481));
    assert(XpDisplay::FontSet(108)==0 && XpDisplay::FontSet(109)==1);
    HostXpLuna::Bytes other;
    assert(!HostXpLuna::Supported(other));
    other.resize(XpDisplay::style_size-1);
    other[0]='M'; other[1]='Z';
    assert(!HostXpLuna::Supported(other));
    other.push_back(0);
    assert(!HostXpLuna::Supported(other)); // Matching length alone is insufficient.
    other.push_back(1);
    assert(!HostXpLuna::Supported(other));
    unsigned char bmp[96] = {};
    auto put = [&](int at, unsigned value) {
        for (int i=0; i<4; ++i) bmp[at+i] = (value >> (8*i)) & 255;
    };
    put(0,40); put(4,1); put(8,2); put(12,(24<<16)|1);
    put(40,0xabcdef); put(44,0x123456);
    Image im;
    for (unsigned bytes=0; bytes<48; ++bytes) assert(!im.Open(bmp,bytes,2));
    assert(!im.Open(nullptr,48,2) && !im.Open(bmp,48,0) && !im.Open(bmp,48,3));
    assert(im.Open(bmp,48,2) && im.height == 1 && im.pitch == -4);
    assert(im.Pixel(0,0,1,1,0) == 0xff123456);
    assert(im.Pixel(0,0,1,1,1) == 0xffabcdef);
    put(8,-2); put(12,(32<<16)|1); put(40,0x42abcdef);
    assert(im.Open(bmp,48,2) && im.pitch == 4 && im.Pixel(0,0,1,1,0) == 0x42abcdef);
    put(8,0x80000000u);
    assert(!im.Open(bmp,48,1) && !im.bits);
    put(4,4); put(8,1); put(12,(4<<16)|1);
    put(32,17);
    assert(!im.Open(bmp,sizeof bmp,1));
    put(32,3); put(40,0xff00ff); put(44,0xfe3210); put(48,0x207089);
    bmp[52]=0x01; bmp[53]=0x2f;
    assert(!im.Open(bmp,55,1));
    assert(im.Open(bmp,56,1,1,1));
    assert(!im.Pixel(0,0,4,1,0) && !im.Pixel(3,0,4,1,0));
    assert(im.Pixel(1,0,4,1,0) == 0xfffe3210 && im.Pixel(2,0,4,1,0) == 0xff207089);
    put(12,(8<<16)|1); bmp[52]=2;
    assert(im.Open(bmp,56,1) && im.Pixel(0,0,4,1,0) == 0xff207089);
    put(16,1);
    assert(!im.Open(bmp,sizeof bmp,1));
    for (int size=1; size<=100; ++size) {
        int previous = -1;
        for (int x=0; x<size; ++x) {
            const int n = Image::Axis(x,size,16,6,7);
            assert(n >= previous && n < 16);
            if (size >= 13 && x < 6) assert(n == x);
            if (size >= 13 && size-x <= 7) assert(n == 16-(size-x));
            previous = n;
        }
    }
    assert(!Lookup(panel_handle,1));
    start_panel = true;
    assert(!Lookup(0,0) && !Lookup(panel_handle,11));
    assert(Lookup(panel_handle,4)->width + panel[6].width == panel[0].width);
    assert(panel[1].height + panel[4].height + panel[2].height + panel[8].height == panel[0].height);
    assert(panel[4].height + panel[2].height == panel[6].height);
    TaskBand band;
    band.Button(1,160); band.Button(1,320); band.Erase(1,0,100);
    assert(band.right == 320);
    band.Erase(1,160,500);
    assert(band.right == 160);
    band.Button(2,90);
    assert(band.right == 90);
    band.Erase(2,-4,500);
    band.Prepare(2,15,0,0x402);
    assert(band.Edge(2,15,0,2,160,28,true) == 0x402);
    assert(band.right == 160);
    assert(!band.ClassicFill(1,15,2,4,156,22) && !band.ClassicFill(2,16,2,4,156,22));
    assert(band.ClassicFill(2,15,2,4,156,22) && !band.ClassicFill(2,15,2,4,156,22));
    band.Prepare(2,15,0,0x402);
    assert(!band.Edge(2,15,160,2,320,28,true));
    assert(!band.ClassicFill(2,15,162,4,150,22));
    band.Edge(2,15,0,2,160,28,false);
    assert(!band.ClassicFill(2,15,2,4,156,22));
    band.Erase(2,0,500);
    assert(!band.right);

    constexpr char launcher[] = R"(C:\WINDOWS\rundll32.exe)";
    constexpr char verb[] = "rundll32 shell32.dll,Control_RunDLL ";
    using XpCompat::PanelCommand;
    assert(XpCompat::InstalledHelper(launcher) == XpCompat::Rundll);
    assert(XpCompat::InstalledHelper("RUNDLL32.EXE") == XpCompat::Rundll);
    assert(XpCompat::InstalledHelper("control.exe") == XpCompat::Control);
    assert(XpCompat::InstalledHelper(R"(C:\windows\CONTROL.exe)") == XpCompat::Control);
    assert(!XpCompat::InstalledHelper(R"(D:\Tools\CONTROL.exe)") && !XpCompat::InstalledHelper(nullptr));
    assert(XpCompat::SystemLauncher(XpCompat::Control) && XpCompat::SystemLauncher(XpCompat::Rundll));
    assert(!XpCompat::SystemLauncher(launcher) && !XpCompat::Launcher(XpCompat::Control));
    assert(XpCompat::PreferInstalledLibrary(R"(C:\WINDOWS\explorer.exe)", "CABINET.dll"));
    assert(XpCompat::PreferInstalledLibrary(XpCompat::Rundll, "imagehlp.dll"));
    assert(!XpCompat::PreferInstalledLibrary(XpCompat::Rundll, "OLEAUT32.dll"));
    assert(!XpCompat::PreferInstalledLibrary("D:\\tools\\control.exe", "cabinet.dll"));
    assert(!XpCompat::PreferInstalledLibrary(XpCompat::Control, "D:\\tools\\cabinet.dll"));
    assert(PanelCommand(XpCompat::Rundll,R"(rundll32 shell32.dll,Control_RunDLL "C:\WINDOWS\SYSTEM\SYSDM.CPL",System)") ==
           R"(rundll32 shell32.dll,Control_RunDLL "C:\WINDOWS\system32\SYSDM.CPL",System)");
    assert(PanelCommand(launcher,"rundll32 shell32.dll,Control_RunDLL sysdm.cpl") ==
           std::string(verb) + R"(C:\WINDOWS\system32\sysdm.cpl)");
    assert(PanelCommand(launcher,R"("rundll32" SHELL32.DLL,Control_RunDLLA "SYSDM.CPL",,2)") ==
           R"("rundll32" SHELL32.DLL,Control_RunDLLA "C:\WINDOWS\system32\SYSDM.CPL",,2)");
    for (const char *part : {"sysdm.cplX", "sysdm.cpl.exe", "other.cpl", "desk.cpl", "\"sysdm.cpl",
                             "sysdm.cpl\\more", "ignore sysdm.cpl", "C:\\tools\\sysdm.cpl", "",
                             "C:\\WINDOWS\\system32\\sysdm.cpl", "C:\\WINDOWS\\SYSTEM\\desk.cpl"})
        assert(PanelCommand(launcher,(std::string(verb)+part).c_str()).empty());
    assert(PanelCommand("other.exe","rundll32 shell32.dll,Control_RunDLL sysdm.cpl").empty());
    assert(PanelCommand(launcher,nullptr).empty());
    assert(PanelCommand(XpCompat::Rundll,R"("C:\WINDOWS\system32\rundll32.exe" C:\WINDOWS\system32\shell32.dll,Control_RunDLL SYSDM.CPL)") ==
           R"("C:\WINDOWS\system32\rundll32.exe" shell32.dll,Control_RunDLL C:\WINDOWS\system32\SYSDM.CPL)");
    assert(PanelCommand(XpCompat::Rundll,R"(rundll32 C:\Other\shell32.dll,Control_RunDLL SYSDM.CPL)").empty());
    const char *network = "rundll32 shell32.dll,Control_RunDLL ncpa.cpl";
    const char *programs = "rundll32 shell32.dll,Control_RunDLL appwiz.cpl";
    assert(PanelCommand(XpCompat::Rundll,network).empty());
    assert(PanelCommand(XpCompat::Rundll,programs).empty());
    XpRuntime::standalone = true;
    assert(PanelCommand(XpCompat::Rundll,network) == std::string(verb)+XpCompat::Connections);
    assert(PanelCommand(XpCompat::Rundll,programs) == std::string(verb)+XpCompat::AppWiz);
    assert(PanelCommand(XpCompat::Rundll,(std::string(programs)+".exe").c_str()).empty());
    assert(PanelCommand(XpCompat::Rundll,R"(rundll32 shell32.dll,Control_RunDLL C:\Tools\appwiz.cpl)").empty());
    assert(PanelCommand(XpCompat::Rundll,R"(rundll32 C:\WINDOWS\system32\shell32.dll,Control_RunDLL "C:\WINDOWS\system32\appwiz.cpl")") ==
           R"(rundll32 shell32.dll,Control_RunDLL "C:\WINDOWS\system32\appwiz.cpl")");
    assert(PanelCommand(XpCompat::Rundll,(std::string(network)+".exe").c_str()).empty());
    assert(PanelCommand(XpCompat::Rundll,R"(rundll32 shell32.dll,Control_RunDLL C:\Tools\ncpa.cpl)").empty());
    XpRuntime::standalone = false;
    XpDisplay::available = true;
    assert(PanelCommand(XpCompat::Rundll,"rundll32 shell32.dll,Control_RunDLL desk.cpl") ==
           std::string(verb) + R"(C:\WINDOWS\system32\desk.cpl)");
    assert(PanelCommand(XpCompat::Rundll,R"(rundll32 shell32.dll,Control_RunDLL "C:\WINDOWS\SYSTEM\DESK.CPL",,4)") ==
           R"(rundll32 shell32.dll,Control_RunDLL "C:\WINDOWS\system32\DESK.CPL",,4)");
    for (const char *part : {"desk.cplX","desk.cpl.exe","other.cpl","\"desk.cpl",
                             "C:\\tools\\desk.cpl","C:\\WINDOWS\\system32\\desk.cpl"})
        assert(PanelCommand(launcher,(std::string(verb)+part).c_str()).empty());
    XpDisplay::available = false;
}
