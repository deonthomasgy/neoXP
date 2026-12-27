// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the REGF reader with a small synthetic hive, no Windows files.
#include "host_xp_registry.h"
#include "../src/registry_hives.h"
#include <cassert>
#include <initializer_list>
#include <string>

namespace {
using namespace HostXpRegistry;
using List = std::initializer_list<unsigned>;

struct Fixture {
    Bytes file = Bytes(0x5000);
    unsigned next = 32;

    Fixture() {
        memcpy(file.data(),"regf",4);
        memcpy(file.data()+4096,"hbin",4);
        put(40,0x4000);
        put(4096+8,0x4000);
    }
    void put(unsigned pos, unsigned value, unsigned n = 4) {
        for (unsigned i=0; i<n; ++i) file.at(pos+i) = value >> (8*i);
    }
    static unsigned body(unsigned index) { return 4096+index+4; }
    unsigned cell(unsigned bytes) {
        const unsigned index = next, length = (bytes+4+7)&~7u;
        next += length;
        assert(next <= 0x4000);
        put(index+4096,0u-length);
        return index;
    }
    void text(unsigned pos, const std::string &name, unsigned width) {
        for (unsigned char c : name) {
            put(pos,c,width);
            pos += width;
        }
    }
    unsigned value(const std::string &name, unsigned type, unsigned length, unsigned data, bool wide = false) {
        const unsigned width = wide ? 2 : 1;
        const unsigned item = cell(20 + width*name.size()), at = body(item);
        memcpy(file.data()+at,"vk",2);
        put(at+2,width*name.size(),2);
        put(at+4,length);
        put(at+8,data);
        put(at+12,type);
        put(at+16,wide ? 0 : 1,2);
        text(at+20,name,width);
        return item;
    }
    unsigned number(const char *name, unsigned n) { return value(name,4,0x80000004,n); }
    unsigned string(const char *name, std::string s, unsigned type = 1) {
        s += '\0';
        const unsigned item = cell(2*s.size());
        text(body(item),s,2);
        return value(name,type,2*s.size(),item,true);
    }
    unsigned list(List children, const char *tag) {
        const unsigned stride = tag[1]=='h' || tag[1]=='f' ? 8 : 4;
        const unsigned item = cell(4+stride*children.size()), at = body(item);
        memcpy(file.data()+at,tag,2);
        put(at+2,children.size(),2);
        unsigned pos = at+4;
        for (auto child : children) {
            put(pos,child);
            pos += stride;
        }
        return item;
    }
    unsigned key(const std::string &name, List children = {}, List values = {}, const char *tag = "li", bool wide = false) {
        const unsigned width = wide ? 2 : 1;
        const unsigned item = cell(76+width*name.size()), at = body(item);
        memcpy(file.data()+at,"nk",2);
        put(at+2,wide ? 0 : 32,2);
        if (children.size()) {
            put(at+20,children.size());
            put(at+28,tag[0]=='r' ? list({list(children,"lh")},"ri") : list(children,tag));
        }
        if (values.size()) {
            const unsigned refs = cell(4*values.size());
            put(at+36,values.size());
            put(at+40,refs);
            unsigned ptr = body(refs);
            for (auto v : values) {
                put(ptr,v);
                ptr += 4;
            }
        }
        put(at+72,width*name.size(),2);
        text(at+76,name,width);
        return item;
    }
    void root(unsigned index) { put(36,index); }
};

const char *field(const XpNt::Profile &profile, const char *path, const char *name) {
    for (unsigned i=0; i<profile.count; ++i) {
        const auto &e = profile.values[i];
        if (!strcmp(e.path,path) && !strcmp(name,e.name)) return e.text;
    }
    return nullptr;
}

void software() {
    Fixture f;
    const unsigned version = f.string("CurrentVersion","5.1");
    auto winlogon = f.key("Winlogon",{},{f.string("Shell","Explorer.exe"),f.string("Other","ignored")});
    auto boot = f.key("boot",{},{f.string("shell",XpNt::Profile::shell_mapping)});
    auto mapping = f.key("IniFileMapping",{f.key("system.ini",{boot})});
    auto cv = f.key("CurrentVersion",{winlogon,mapping},{
        version, f.string("CurrentBuildNumber","2600"), f.string("CSDVersion","Service Pack 3"),
        f.string("ProductName","Windows XP Home Edition"),f.string("Ignored","not imported")});
    auto nt = f.key("windows nt",{cv},{},"lf",true);
    auto cmd = f.key("{2559A1F3-21D7-11D4-BDAF-00C04F60B9F0}",{},{f.string("","Run...")});
    auto association = [&](const char *name, const char *verb, const char *command) {
        auto open = f.key(verb,{f.key("command",{},{f.string("",command)})});
        return f.key(name,{f.key("shell",{open})});
    };
    const char *link = "{00021401-0000-0000-C000-000000000046}";
    auto menu = f.key("ContextMenuHandlers",{f.key(link),f.key("Unrelated")});
    auto ext = f.key("shellex",{f.key("MayChangeDefaultMenu")});
    auto history = f.key("{53BD6B4E-3780-4693-AFC3-7161C2F3EE9C}",
        {f.key("InProcServer32",{},{f.string("","%SystemRoot%\\system32\\shdocvw.dll"),
                                     f.string("ThreadingModel","Apartment")})});
    auto fileLinks = f.key("shellex",{
        f.key("{000214F9-0000-0000-C000-000000000046}",{},{f.string("",link)}),
        f.key("{000214EE-0000-0000-C000-000000000046}",{},{f.string("","other")})});
    constexpr char viewer[] = "rundll32.exe C:\\WINDOWS\\system32\\shimgvw.dll,ImageView_Fullscreen %1";
    auto classes = f.key("Classes",{
        f.key(".jpg",{},{f.string("","jpegfile")}),
        association("jpegfile","open",viewer),
        f.key(".png",{},{f.string("","pngfile")}),
        association("pngfile","open","rundll32.exe C:\\Temp\\shimgvw.dll,ImageView_Fullscreen %1"),
        f.key(".bmp",{},{f.string("","other")}),
        association("other","open",viewer),
        f.key("CLSID",{cmd,f.key(link,{ext}),history}),
        f.key(".lnk",{fileLinks}),
        f.key("lnkfile",{f.key("shellex",{menu})}),
        f.key(".exe",{},{f.string("","exefile")}),
        association("exefile","open","\"%1\" %*"),
        f.key(".txt",{},{f.string("","txtfile")}),
        f.key(".ini",{},{f.string("","malformed")}),
        association("txtfile","open","%SystemRoot%\\system32\\NOTEPAD.EXE %1"),
        association("inifile","open","C:\\Temp\\NOTEPAD.EXE %1"),
        association("cplfile","cplopen","different.exe"),
        association("Folder","open","%SystemRoot%\\Explorer.exe /idlist,%I,%L"),
    });
    const char *common = "C:\\Documents and Settings\\All Users\\Start Menu\\Programs";
    auto folders = f.key("Shell Folders",{},{f.string("Common Programs",common),
                                            f.string("Common Start Menu","\\\\other\\menu")});
    auto explorer = f.key("Explorer",{folders});
    auto localZone = f.key("0",{},{f.number("1806",3),f.number("Flags",33),f.number("Other",1)});
    auto otherZone = f.key("3",{},{f.number("1806",0)});
    auto internet = f.key("Internet Settings",{f.key("Lockdown_Zones",{localZone,otherZone})});
    auto windows = f.key("Windows",{f.key("CurrentVersion",{explorer,internet})});
    f.root(f.key("ROOT",{f.key("microsoft",{nt,windows},{},"lh"),classes},{},"ri"));
    XpNt::Profile p{};
    assert(Software(f.file,p) && p.count == 5);
    assert(p.version.major == 5 && p.version.minor == 1 && p.version.build == 2600);
    assert(p.version.sp_major == 3 && (p.version.suite&0x200));
    assert(!field(p,XpNt::Profile::current,"Ignored"));
    const auto run = field(p,"Software\\Classes\\CLSID\\{2559A1F3-21D7-11D4-BDAF-00C04F60B9F0}","");
    assert(run && !strcmp(run,"Run..."));
    auto shell = [&](const char *path) -> const char * {
        for (unsigned i=0; i<p.shell_count; ++i)
            if (!strcmp(p.shell[i].path,path)) return p.shell[i].text;
        return nullptr;
    };
    const char *open = shell("Software\\Classes\\exefile\\shell\\open\\command");
    assert(!strcmp(shell(XpNt::Profile::boot),XpNt::Profile::shell_mapping));
    assert(!strcmp(shell(XpNt::Profile::winlogon),"Explorer.exe"));
    const char *text = shell("Software\\Classes\\txtfile\\shell\\open\\command");
    assert(text && !strcmp(text,"C:\\WINDOWS\\system32\\NOTEPAD.EXE %1"));
    assert(!strcmp(shell("Software\\Classes\\.txt"),"txtfile"));
    assert(!shell("Software\\Classes\\.ini"));
    const auto *mru = shell("Software\\Classes\\CLSID\\{53bd6b4e-3780-4693-afc3-7161c2f3ee9c}\\InprocServer32");
    assert(mru && !strcmp(mru,"C:\\WINDOWS\\system32\\shdocvw.dll"));
    const auto *shortcut = shell("Software\\Classes\\.lnk\\ShellEx\\{000214F9-0000-0000-C000-000000000046}");
    assert(shortcut && !strcmp(shortcut,link));
    assert(!shell("Software\\Classes\\.lnk\\ShellEx\\{000214EE-0000-0000-C000-000000000046}"));
    assert(!shell("Software\\Classes\\inifile\\shell\\open\\command"));
    assert(open && !strcmp(open,"\"%1\" %*"));
    assert(!shell("Software\\Classes\\cplfile\\shell\\cplopen\\command"));
    const char *folder = shell("Software\\Classes\\Folder\\shell\\open\\command");
    assert(folder && !strcmp(folder,"C:\\WINDOWS\\Explorer.exe /idlist,%I,%L"));
    unsigned markers = 0, locations = 0, policies = 0;
    for (unsigned i=0; i<p.shell_count; ++i) {
        const auto &entry = p.shell[i];
        if (strstr(entry.path,"Internet Settings")) {
            assert(strstr(entry.path,"Lockdown_Zones\\0") && entry.type == 4);
            unsigned number = 0;
            std::memcpy(&number,entry.text,sizeof number);
            assert((!strcmp(entry.name,"1806") && number == 3) ||
                   (!strcmp(entry.name,"Flags") && number == 33));
            ++policies;
        }
        if (!entry.name) {
            assert(strstr(entry.path,link) && !strstr(entry.path,"Unrelated"));
            ++markers;
        }
        if (strstr(entry.path,"User Shell Folders")) {
            assert(!strcmp(entry.name,"Common Programs") && !strcmp(entry.text,common));
            ++locations;
        }
    }
    assert(markers == 2 && locations == 1 && policies == 2);
    constexpr char imagePath[] = "Software\\Classes\\jpegfile\\shell\\open\\command";
    assert(!shell(imagePath) && !shell("Software\\Classes\\.jpg"));
    p.shell_count = 0;
    ShellDefaults(Hive(f.file),p,true);
    assert(shell(imagePath) && !strcmp(shell(imagePath),viewer));
    assert(shell("Software\\Classes\\.jpg") && !strcmp(shell("Software\\Classes\\.jpg"),"jpegfile"));
    assert(!shell("Software\\Classes\\pngfile\\shell\\open\\command"));
    assert(!shell("Software\\Classes\\.bmp") && !shell("Software\\Classes\\other\\shell\\open\\command"));
    const unsigned data = View{f.file.data(),unsigned(f.file.size())}.dword(Fixture::body(version)+8);
    f.put(Fixture::body(data),'6',2);
    XpNt::Profile other{};
    assert(!Software(f.file,other));
}

void folderOptions() {
    Fixture f;
    constexpr char path[] = "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
    auto option = [&](const char *key, const char *name, const char *target, unsigned root, const char *label) {
        return f.key(key,{},{
            f.string("Type","checkbox"), f.string("Text",label), f.string("RegPath",target),
            f.string("ValueName",name), f.number("HKeyRoot",root), f.number("CheckedValue",1),
            f.number("UncheckedValue",0), f.number("DefaultValue",1), f.string("Unrelated","ignored")});
    };
    const auto current = 0x80000001u;
    const char *label = "@shell32.dll,-30503";
    auto group = f.key("Folder",{
        option("HideFileExt","HideFileExt",path,current,label),
        option("FriendlyTree","FriendlyTree",path,0x80000002,label),
        option("ClassicViewState","ClassicViewState","Software\\Other",current,label),
        option("PersistBrowsers","OtherValue",path,current,label),
        option("ShowInfoTip","ShowInfoTip",path,current,"@other.dll,-3"),
        option("Other","Other",path,current,label),
        f.key("DisableThumbCache",{},{f.string("Type","checkbox"),f.string("Text",label)})},
        {f.string("Type","group"),f.string("Text","@shell32.dll,-30498"),
         f.string("Bitmap","%SystemRoot%\\system32\\SHELL32.dll,4",2)});
    auto explorer = f.key("Explorer",{f.key("Advanced",{group})});
    auto windows = f.key("Windows",{f.key("CurrentVersion",{explorer})});
    f.root(f.key("ROOT",{f.key("Microsoft",{windows})}));
    XpNt::Profile p{};
    ShellDefaults(Hive(f.file),p,false);
    assert(p.shell_count==11);
    unsigned fields = 0;
    for (unsigned i=0; i<p.shell_count; ++i) {
        const auto &v = p.shell[i];
        assert(v.name && strcmp(v.name,"Unrelated"));
        if (std::string(v.path)==std::string(path)+"\\Folder") continue;
        assert(std::string(v.path)==std::string(path)+"\\Folder\\HideFileExt");
        if (!strcmp(v.name,"Text"))
            assert(!strcmp(v.text,"@C:\\WINDOWS\\system32\\shell32.dll,-30503"));
        if (!strcmp(v.name,"HKeyRoot")) {
            unsigned value;
            std::memcpy(&value,v.text,4);
            assert(v.type==4 && value==current);
        }
        ++fields;
    }
    assert(fields==8);
    p.shell_count=sizeof p.shell/sizeof *p.shell-4;
    const auto start=p.shell_count;
    ShellDefaults(Hive(f.file),p,false);
    assert(p.shell_count==start+3); // No room for another complete checkbox.
}

void installedPrograms() {
    Fixture f;
    const auto name = f.string("DisplayName","Fixture Program");
    const auto remove = f.string("UninstallString","unused.exe",2);
    auto entry = f.key("Example",{},{
        name,remove,f.string("DisplayVersion","1.25"),f.string("Publisher","Fixture"),
        f.number("EstimatedSize",256),f.string("ModifyPath","ignored.exe"),
        f.string("DisplayIcon","unused.exe,1"),f.string("ProductID","ignored")},"li",true);
    auto list = f.key("Uninstall",{
        entry,f.key("Hidden",{},{name,remove,f.number("SystemComponent",1)}),
        f.key("No display",{},{remove}),f.key("No command",{},{name}),
        f.key("Parent\\Child",{},{name,remove}),f.key("Empty",{},{f.string("DisplayName",""),remove}),
        f.key("Indirect",{},{f.string("DisplayName","@other.dll,-1"),remove})});
    auto version = f.key("CurrentVersion",{list});
    f.root(f.key("ROOT",{f.key("Microsoft",{f.key("Windows",{version})})}));
    XpNt::Profile p{};
    InstalledPrograms(Hive(f.file),p);
    assert(p.program_count==1);
    const auto &item = p.programs[0];
    assert(!strcmp(item.key,"Example") && !strcmp(item.name,"Fixture Program") &&
           !strcmp(item.version,"1.25") && !strcmp(item.publisher,"Fixture") && item.size_kb==256);
    // Inspect the final projection too. The program is visible but has
    // no installer command or other actionable registration.
    using namespace Registry::HiveImport;
    Arena storage;
    Import guest(storage);
    Import::Input input;
    input.xp_profile = true;
    input.nt = &p;
    assert(!guest.Run(input));
    unsigned fields = 0;
    for (unsigned i=0; i<guest.made.count; ++i) {
        const auto &key = guest.made[i];
        if (!SameFolded(key.path,Text("Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Example"))) continue;
        assert(!key.hive);
        for (unsigned v=guest.keys[key.selected].first; v!=None; v=guest.values[v].next) {
            const auto &value = guest.values[v];
            const std::string field(value.name.p,value.name.n);
            if (field=="UninstallString") assert(value.type==1 && !value.size);
            else if (field=="NoRemove" || field=="NoModify" || field=="NoRepair")
                assert(value.type==4 && value.size==4 && !memcmp(value.data,"\1\0\0\0",4));
            else assert(field=="DisplayName" || field=="DisplayVersion" || field=="Publisher" || field=="EstimatedSize");
            ++fields;
        }
    }
    assert(fields==8);
}

void systemHive() {
    Fixture f;
    const auto type = f.number("Type",32), start = f.number("Start",2);
    auto svc = f.key("Themes",{},{
        type,start,f.string("DisplayName","Theme service"),f.string("ImagePath","%SystemRoot%\\test.exe",2),
        f.string("DependOnService",std::string("RpcSs\0Tcpip\0",12),7),
        f.string("DependOnGroup",std::string("Network\0",8),7),f.string("Description","Test service"),
        f.string("ObjectName","LocalSystem"), f.number("Tag",77)},"li",true);
    auto services = f.key("Services",{
        svc,f.key("THEMES",{},{type,start}),f.key("Malformed",{},{start,f.number("Type",3)}),
        f.key("NoStart",{},{type}),f.key("BadStart",{},{type,f.number("Start",5)}),
        f.key("Invalid/Name",{},{type,start}),
        f.key("BadSize",{},{type,f.value("Start",4,0x80000006,2)}),
        f.key("Driver",{},{f.number("Type",1),f.number("Start",0)})},{},"lh");
    const unsigned pristine = f.number("Pristine",1);
    auto profiles = f.key("Hardware Profiles",{f.key("0000",{},{pristine}),
                          f.key("0001",{},{f.string("FriendlyName","Workstation"),f.number("DockState",7)})});
    auto config = f.key("IDConfigDB",{profiles},{f.number("CurrentConfig",1)});
    auto name = f.key("ComputerName",{f.key("ComputerName",{},{f.string("ComputerName","TEST-PC")})});
    auto ctl = f.key("Control",{config,name,f.key("Windows",{},{f.number("CSDVersion",0x0302)})});
    auto active = f.key("ControlSet002",{ctl,services});
    auto select = f.key("Select",{},{f.number("Current",2)});
    f.root(f.key("ROOT",{select,f.key("ControlSet001"),active},{},"lf"));
    XpNt::Profile p{};
    System(f.file,p);
    assert(XpNt::service_count == 2);
    const auto &s = XpNt::services[0];
    assert(!strcmp(s.name,"Themes") && !strcmp(s.display,"Theme service") && s.type == 32 && s.start == 2);
    assert(!strcmp(s.path,"%SystemRoot%\\test.exe") && !strcmp(s.description,"Test service"));
    assert(!strcmp(s.account,"LocalSystem") && s.tag == 77 && s.error == 1);
    constexpr char expected[] = "RpcSs\0Tcpip\0+Network\0";
    assert(!memcmp(s.dependencies,expected,sizeof expected));
    assert(XpNt::services[1].type == 1 && XpNt::services[1].start == 0);
    assert(!strcmp(XpNt::computer_name,"TEST-PC") && p.version.sp_major == 3 && p.version.sp_minor == 2);
    constexpr char path[] = "System\\CurrentControlSet\\Control\\IDConfigDB\\Hardware Profiles\\0001";
    const auto friendly = field(p,path,"FriendlyName");
    assert(friendly && !strcmp(friendly,"Workstation"));
    f.put(Fixture::body(pristine)+8,0);
    XpNt::Profile noTemplate{};
    System(f.file,noTemplate);
    assert(!field(noTemplate,path,"FriendlyName"));
    System({},noTemplate);
    assert(!XpNt::service_count && !XpNt::computer_name[0]);
}

void sessionSounds() {
    XpNt::Profile profile{};
    auto load = [&](const std::string &start, const std::string &stop) {
        Fixture f;
        auto opening = f.key("SystemStart",{f.key(".Current",{}, {f.string("",start,2)}),
            f.key(".Default",{}, {f.string("","%SystemRoot%\\Media\\XP Start.wav",2)})});
        auto closing = f.key("SystemExit",{f.key(".Current",{}, {f.string("",stop)}),
            f.key(".Default",{}, {f.string("","C:\\Windows\\Media\\XP Exit.wav")})});
        auto apps = f.key("Apps",{f.key(".Default",{opening,closing})});
        f.root(f.key("NTUSER",{f.key("AppEvents",{f.key("Schemes",{apps})})}));
        SessionSounds(Hive(f.file),profile);
    };
    load("%SystemRoot%\\media\\Windows XP Startup.wav", "c:\\windows\\Media\\Closing.WAV");
    assert(!strcmp(profile.startup,"C:\\WINDOWS\\Media\\Windows XP Startup.wav"));
    assert(!strcmp(profile.shutdown,"C:\\WINDOWS\\Media\\Closing.WAV"));
    assert(!strcmp(profile.default_startup,"C:\\WINDOWS\\Media\\XP Start.wav"));
    assert(!strcmp(profile.default_shutdown,"C:\\WINDOWS\\Media\\XP Exit.wav"));
    Fixture missing;
    SessionSounds(Hive(missing.file),profile);
    assert(profile.startup[0] && profile.shutdown[0]);
    load("", "C:\\Windows\\Media\\..\\unrelated.wav");
    assert(!profile.startup[0] && !profile.shutdown[0]);
    load("\\\\server\\share\\start.wav", "%SystemRoot%\\Media\\wrong.exe");
    assert(!profile.startup[0] && !profile.shutdown[0]);
    load("C:\\Windows\\Media\\"+std::string(256,'x')+".wav", "%SystemRoot%\\Media\\test.wav:bad.wav");
    assert(!profile.startup[0] && !profile.shutdown[0]);
}

void invalidData() {
    Fixture f;
    const unsigned root = f.key("root");
    f.root(root);
    auto cycle = f.list({0},"ri");
    f.put(Fixture::body(cycle)+4,cycle);
    f.put(Fixture::body(root)+20,1);
    f.put(Fixture::body(root)+28,cycle);
    const Hive cyclic(f.file);
    assert(cyclic.root.n && !cyclic.child(cyclic.root,"child").n);
    f.put(Fixture::body(cycle)+2,65535,2);
    XpNt::Profile p{};
    assert(!Software(f.file,p));
    f.put(4096+root,80); // free cell
    assert(!Hive(f.file).root.n);
    f.put(4096+root,0x80000000);
    assert(!Hive(f.file).root.n);
    f.root(0xfffffff8);
    assert(!Hive(f.file).root.n);
    f.file.resize(4097);
    assert(!Hive(f.file).root.n);
}
}
int main() {
    software();
    folderOptions();
    installedPrograms();
    systemHive();
    sessionSounds();
    invalidData();
    puts("PASS XP registry reader, active control set, hardware profiles and service catalog");
}
