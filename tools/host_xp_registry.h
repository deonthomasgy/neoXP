// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../src/xp_nt_profile.h"
#include "../src/xp_display.h"
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <vector>

// Read a bounded subset of XP REGF from the user's extracted C folder.
// No mounted NT volume, Windows service or writes to an NT hive are needed.
namespace HostXpRegistry {
using Bytes = std::vector<unsigned char>;
struct View {
    const unsigned char *p = nullptr;
    unsigned n = 0;
    unsigned word(unsigned at) const {
        return at <= n && n-at >= 2 ? unsigned(p[at]) | (unsigned(p[at+1])<<8) : 0;
    }
    unsigned dword(unsigned at) const {
        return at <= n && n-at >= 4 ? word(at) | (word(at+2)<<16) : 0;
    }
    bool tag(char a, char b) const { return n >= 2 && p[0] == a && p[1] == b; }
    bool matches(unsigned at, unsigned length, bool compressed, const char *name) const {
        const unsigned stride = compressed ? 1 : 2;
        if (at > n || length > n-at || length != stride*strlen(name)) return false;
        auto folded = [](unsigned c) { return c >= 'a' && c <= 'z' ? c-32 : c; };
        for (unsigned i=0; i<length; i+=stride) {
            unsigned ch = compressed ? p[at+i] : word(at+i);
            if (folded(ch) != folded(static_cast<unsigned char>(name[i/stride]))) return false;
        }
        return true;
    }
};

class Hive {
    View bins;
    View cell(unsigned at) const {
        if ((at&7) || at > bins.n || bins.n-at < 8) return {};
        const unsigned size = 0u-bins.dword(at);
        // An allocated cell has a negative, eight-byte aligned length.
        if (size < 8 || (size&7) || size > bins.n-at) return {};
        return {bins.p+at+4,size-4};
    }
    template<class Visitor>
    bool visit(View list, Visitor &visitor, unsigned depth, unsigned &budget) const {
        if (!depth || list.n < 4) return false;
        const bool indirect = list.tag('r','i');
        const unsigned stride = list.tag('l','h') || list.tag('l','f') ? 8 :
                                indirect || list.tag('l','i') ? 4 : 0;
        const unsigned count = list.word(2);
        if (!stride || count > (list.n-4)/stride || count > budget) return false;
        budget -= count;
        for (unsigned i=0; i<count; ++i) {
            View item = cell(list.dword(4+i*stride));
            if (indirect) {
                if (visit(item,visitor,depth-1,budget)) return true;
            } else if (item.n >= 76 && item.tag('n','k') && item.word(72) <= item.n-76 &&
                       visitor(item)) return true;
        }
        return false;
    }
public:
    View root;
    explicit Hive(const Bytes &file) {
        if (file.size() < 0x2000 || file.size() > 64*1024*1024 ||
            std::memcmp(file.data(),"regf",4) || std::memcmp(file.data()+4096,"hbin",4)) return;
        const View base{file.data(),4096};
        const unsigned size = base.dword(40);
        if (!size || size > file.size()-4096) return;
        bins = {base.p+4096,size};
        root = cell(base.dword(36));
        if (root.n < 76 || !root.tag('n','k')) root = {};
    }
    template<class Visitor>
    void children(View parent, Visitor visitor) const {
        if (parent.n < 76 || !parent.dword(20)) return;
        unsigned budget = 65536;
        visit(cell(parent.dword(28)), visitor, 8, budget);
    }
    View child(View parent, const char *key) const {
        View found{};
        children(parent,[&](View item) {
            if (!item.matches(76,item.word(72),item.word(2)&32,key)) return false;
            found = item;
            return true;
        });
        return found;
    }
    View value(View key, const char *name, unsigned type) const {
        if (key.n < 76) return {};
        const unsigned count = key.dword(36);
        View list = cell(key.dword(40));
        if (count > list.n/4 || count > 16384) return {};
        for (unsigned i=0; i<count; ++i) {
            View vk = cell(list.dword(4*i));
            if (vk.n < 20 || !vk.tag('v','k') || vk.dword(12) != type ||
                !vk.matches(20,vk.word(2),vk.word(16)&1,name)) continue;
            const unsigned length = vk.dword(4), size = length & 0x7fffffff;
            View data = length >> 31 ? View{vk.p+8,4} : cell(vk.dword(8));
            if (size && size <= data.n) return {data.p,size};
        }
        return {};
    }
    const char *copy(View key, const char *name, XpNt::Profile &profile, const char *path) const {
        View data = value(key,name,1);
        if (!data.n || (data.n&1) || profile.count >= sizeof profile.values/sizeof *profile.values) return nullptr;
        auto &entry = profile.values[profile.count];
        if (data.n/2 > sizeof entry.text || std::strlen(path) >= sizeof entry.path) return nullptr;
        unsigned i=0;
        for (; i<data.n/2; ++i) {
            const unsigned c = data.word(2*i);
            if (!c) break;
            if (i+1 == sizeof entry.text) return nullptr;
            // The Win9x registry provider expects single-byte text.
            entry.text[i] = c < 128 || (c >= 160 && c < 256) ? char(c) : '?';
        }
        entry.text[i] = 0;
        entry.name = name;
        entry.type = 1;
        std::strcpy(entry.path,path);
        ++profile.count;
        return entry.text;
    }
};

// Read only the two session aliases. Accept local WAV names in XP's Media
// directory, never expand arbitrary variables or follow an external path.
// An explicit empty selection in the user hive overrides Default User.
inline void SessionSounds(const Hive &hive, XpNt::Profile &profile)
{
    auto apps = hive.root;
    for (const char *key : {"AppEvents", "Schemes", "Apps", ".Default"})
        apps = hive.child(apps, key);
    auto sound = [&](const char *event, const char *scheme, char (&dest)[260]) {
        const auto key = hive.child(hive.child(apps, event), scheme);
        if (!key.n) return;
        dest[0] = 0;
        auto value = hive.value(key, "", 2);
        if (!value.n) value = hive.value(key, "", 1);
        if (value.n < 12 || (value.n & 1) || value.word(value.n-2) ||
            !value.matches(value.n-10, 8, false, ".wav")) return;
        constexpr char media[] = "C:\\WINDOWS\\Media\\";
        for (const char *prefix : {"%SystemRoot%\\Media\\", media}) {
            const unsigned bytes = 2 * std::strlen(prefix);
            if (!value.matches(0, bytes, false, prefix)) continue;
            const unsigned length = (value.n - bytes) / 2 - 1;
            if (length <= 4 || length > sizeof dest - sizeof media) return;
            for (unsigned i = 0; i < length; ++i) {
                const unsigned c = value.word(bytes + 2*i);
                if (c < 32 || c > 126 || std::strchr("\\/:*?\"<>|", c)) return;
                dest[sizeof media - 1 + i] = char(c);
            }
            std::memcpy(dest, media, sizeof media - 1);
            dest[sizeof media - 1 + length] = 0;
            return;
        }
    };
    sound("SystemStart", ".Current", profile.startup);
    sound("SystemExit", ".Current", profile.shutdown);
    sound("SystemStart", ".Default", profile.default_startup);
    sound("SystemExit", ".Default", profile.default_shutdown);
}

// Supply the active XP profile to SYSDM's Hardware Profiles dialog. The
// virtual machine's device tree is separate from the offline NT install.
inline void HardwareProfile(const Hive &hive, View control, XpNt::Profile &profile)
{
    const View config = hive.child(control,"IDConfigDB");
    const auto active = hive.value(config,"CurrentConfig",4);
    if (active.n != 4 || !active.dword(0) || active.dword(0) > 9999) return;
    char id[12], path[96];
    std::snprintf(id,sizeof id,"%04u",active.dword(0));
    constexpr auto base = XpNt::Profile::config;
    std::snprintf(path,sizeof path,"%s\\Hardware Profiles\\%s",base,id);
    const auto profiles = hive.child(config,"Hardware Profiles");
    const View selected = hive.child(profiles,id), pristine = hive.child(profiles,"0000");
    // XP subtracts the hidden 0000 template from the key count before
    // sizing its array. Publishing just the active key would underallocate.
    if (!selected.n || !hive.value(pristine,"Pristine",4).dword(0) ||
        profile.count + 12 > sizeof profile.values/sizeof *profile.values) return;
    auto number = [&](View key, const char *name, const char *target) {
        const auto data = hive.value(key,name,4);
        if (data.n != 4 || profile.count >= sizeof profile.values/sizeof *profile.values) return;
        auto &entry = profile.values[profile.count];
        if (std::strlen(target) >= sizeof entry.path) return;
        entry.name = name;
        std::strcpy(entry.path,target);
        entry.type = 4;
        std::memcpy(entry.text,data.p,4);
        ++profile.count;
    };
    if (!hive.copy(selected,"FriendlyName",profile,path)) return;
    constexpr char zero[] = "System\\CurrentControlSet\\Control\\IDConfigDB\\Hardware Profiles\\0000";
    number(pristine,"Pristine",zero);
    for (const char *name : {"CurrentConfig","UserWaitInterval","IsPortable"})
        number(config,name,base);
    for (const char *name : {"PreferenceOrder","Aliasable","Cloned","DockState"})
        number(selected,name,path);
}

// Accept only the installed XP ThemeUI server and the Desk page handler.
// The native host expands the known system root itself. No arbitrary path
// from an offline COM entry becomes an executable dependency.
inline bool DisplayPages(const Hive &hive, View classes)
{
    auto matches = [](View v, const char *text) {
        return v.n >= 2 && v.word(v.n-2) == 0 && v.matches(0,v.n-2,false,text);
    };
    for (const char *id : XpDisplay::classes) {
        auto server = hive.child(hive.child(classes,id),"InprocServer32");
        if (!matches(hive.value(server,"",2),"%SystemRoot%\\system32\\themeui.dll") ||
            !matches(hive.value(server,"ThreadingModel",1),"Apartment")) return false;
    }
    auto path = hive.root;
    for (const char *key : {"Microsoft","Windows","CurrentVersion","Controls Folder",
                            "Desk","shellex","PropertySheetHandlers","PlusPack CPL Extension"})
        path = hive.child(path,key);
    return matches(hive.value(path,"",1),XpDisplay::extension);
}

// BROWSEUI builds the View page from these installed descriptors. Project
// only XP Explorer's per-user preferences. Never let a descriptor redirect
// a write to a different key, an arbitrary value name or a machine policy.
template<class Field>
inline void FolderOptions(const Hive &hive, View explorer, XpNt::Profile &profile, Field field)
{
    const auto folder = hive.child(hive.child(explorer,"Advanced"),"Folder");
    if (!folder.n) return;
    constexpr char advanced[] = "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
    constexpr char cabinet[] = "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\CabinetState";
    constexpr char icons[] = "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\HideMyComputerIcons";
    struct Descriptor { const char *key, *value, *path; };
    const Descriptor options[] = {
        {"ClassicViewState","ClassicViewState",advanced},
        {"ControlPanelInMyComputer","{21EC2020-3AEA-1069-A2DD-08002B30309D}",icons},
        {"DesktopProcess","SeparateProcess",advanced},
        {"DisableThumbCache","DisableThumbnailCache",advanced},
        {"FolderSizeTip","FolderContentsInfoTip",advanced},
        {"FriendlyTree","FriendlyTree",advanced},
        {"Hidden",nullptr,nullptr},
        {"HideFileExt","HideFileExt",advanced},
        {"NetCrawler","NoNetCrawling",advanced},
        {"PersistBrowsers","PersistBrowsers",advanced},
        {"ShowCompColor","ShowCompColor",advanced},
        {"ShowFullPath","FullPath",cabinet},
        {"ShowFullPathAddress","FullPathAddress",cabinet},
        {"ShowInfoTip","ShowInfoTip",advanced},
        {"SuperHidden","ShowSuperHidden",advanced},
        {"WebViewBarricade","WebViewBarricade",advanced},
    };
    auto project = [&](View key, const char *subkey, const char *target, const char *value, bool radio=false) {
        if (!key.n) return false;
        char path[160];
        std::snprintf(path,sizeof path,"%s\\Folder%s%s",advanced,*subkey ? "\\" : "",subkey);
        const unsigned start = profile.shell_count;
        auto text = [&](const char *name, const char *expected) {
            const unsigned before = profile.shell_count;
            field(key,path,name,expected);
            return profile.shell_count != before;
        };
        auto resource = [&](const char *name) {
            if (!text(name,nullptr)) return false;
            const char *src = profile.shell[profile.shell_count-1].text;
            constexpr char prefix[] = "@shell32.dll,-";
            if (strncasecmp(src,prefix,sizeof prefix-1)) return false;
            const char *id = src + sizeof prefix-1;
            const auto digits = std::strspn(id,"0123456789");
            if (!digits || digits>5 || id[digits]) return false;
            // Resource-only loads do not search the XP system directory.
            // Keep the installed resource ID and qualify this one DLL.
            char local[64] = "@C:\\WINDOWS\\system32\\";
            std::strcat(local,src+1);
            std::strcpy(profile.shell[profile.shell_count-1].text,local);
            return true;
        };
        auto number = [&](const char *name) {
            const auto data = hive.value(key,name,4);
            if (data.n!=4 || profile.shell_count >= sizeof profile.shell / sizeof *profile.shell ||
                (!std::strcmp(name,"HKeyRoot") ? data.dword(0)!=0x80000001 : data.dword(0)>2)) return false;
            auto &entry = profile.shell[profile.shell_count++];
            std::strcpy(entry.path,path);
            entry.name = name;
            entry.type = 4;
            std::memcpy(entry.text,data.p,4);
            return true;
        };
        bool valid = text("Type",target ? (radio ? "radio" : "checkbox") : "group") && resource("Text");
        if (valid && target) {
            valid = text("RegPath",target) && text("ValueName",value) && number("HKeyRoot") &&
                    number("DefaultValue") && number("CheckedValue") && (radio || number("UncheckedValue"));
            if (valid && !std::strcmp(subkey,"SuperHidden")) valid = resource("WarningIfNotDefault");
        } else if (valid) {
            valid = text("Bitmap","C:\\WINDOWS\\system32\\shell32.dll,4");
        }
        if (!valid) profile.shell_count = start; // Skip incomplete descriptors as a unit.
        return valid;
    };
    if (!project(folder,"",nullptr,nullptr)) return;
    for (const auto &option : options) {
        const auto key = hive.child(folder,option.key);
        if (!project(key,option.key,option.path,option.value) || option.path) continue;
        project(hive.child(key,"NOHIDDEN"),"Hidden\\NOHIDDEN",advanced,"Hidden",true);
        project(hive.child(key,"SHOWALL"),"Hidden\\SHOWALL",advanced,"Hidden",true);
    }
}

// Restrict shell defaults to file associations, desktop namespace
// identifiers and their display metadata. Never copy arbitrary open
// commands, extension servers or executable paths from the hive.
inline void ShellDefaults(const Hive &hive, XpNt::Profile &profile, bool imaging)
{
    using Entry = XpNt::Profile::ShellEntry;
    auto field = [&](View key, const char *path, const char *name, const char *expected = nullptr) {
        if (profile.shell_count >= sizeof profile.shell / sizeof(Entry)) return;
        Entry &entry = profile.shell[profile.shell_count];
        if (std::strlen(path) >= sizeof entry.path) return;
        unsigned type = 1;
        View value = hive.value(key,name,type);
        if (!value.n) value = hive.value(key,name,type=2);
        if (!value.n && (!std::strcmp(name,"Attributes") || !std::strcmp(name,"CallForAttributes"))) {
            value = hive.value(key,name,type=4);
            if (!value.n) value = hive.value(key,name,type=3);
        }
        if (!value.n) return;
        if (type == 4 || type == 3) {
            if (value.n != 4) return;
            std::memcpy(entry.text,value.p,4);
        } else {
            if (value.n&1 || value.n/2 > sizeof entry.text) return;
            unsigned n = 0;
            for (; n<value.n/2; ++n) {
                const unsigned c = value.word(n*2);
                if (!c) break;
                if (n+1 >= sizeof entry.text || c >= 256) return;
                entry.text[n] = char(c);
            }
            entry.text[n] = 0;
            // Use the local path of the imported Windows tree, never a
            // variable inherited from the Mac hosting the guest.
            unsigned prefix = entry.text[0]=='@';
            const char *part = entry.text+prefix;
            if (n>=prefix+12 && !strncasecmp(part,"%SystemRoot%",12)) {
                std::memmove(entry.text+prefix+10,part+12,n-prefix-12+1);
                std::memcpy(entry.text+prefix,"C:\\WINDOWS",10);
            }
            type=1;
        }
        if (expected && (type != 1 || strcasecmp(entry.text,expected))) return;
        std::strcpy(entry.path,path);
        entry.name=name;
        entry.type=type;
        ++profile.shell_count;
    };
    // XP redirects SYSTEM.INI [boot] shell to the NT Winlogon key.
    // Import only this mapping and the supported Explorer shell.
    auto nt = hive.root;
    for (const char *key : {"Microsoft","Windows NT","CurrentVersion"}) nt = hive.child(nt,key);
    auto boot = hive.child(hive.child(hive.child(nt,"IniFileMapping"),"system.ini"),"boot");
    field(boot,XpNt::Profile::boot,"Shell",XpNt::Profile::shell_mapping);
    field(hive.child(nt,"Winlogon"),XpNt::Profile::winlogon,"Shell","Explorer.exe");
    // Explorer merges the user's shortcuts with the machine-wide ones.
    // XP stores the expanded guest paths in Shell Folders. Only project
    // those local paths into User Shell Folders, without using the host's
    // environment to expand %ALLUSERSPROFILE%.
    auto version = hive.root;
    for (const char *key : {"Microsoft","Windows","CurrentVersion"}) version = hive.child(version,key);
    const auto explorer = hive.child(version,"Explorer");
    // XP SHELL32 asks URLMON about local shell verbs before displaying
    // My Documents. Let XP decide using the installed local-machine zone.
    auto settings = [&](View root, const char *prefix) {
        for (const auto *name : {"Microsoft","Windows","CurrentVersion","Internet Settings"})
            root = hive.child(root,name);
        for (const auto *group : {"Zones","Lockdown_Zones"}) {
            const auto zone = hive.child(hive.child(root,group),"0");
            for (const char *name : {"Flags","1806"}) {
                const auto value = hive.value(zone,name,4);
                if (value.n != 4 || profile.shell_count >= sizeof profile.shell / sizeof(Entry)) continue;
                auto &entry = profile.shell[profile.shell_count++];
                entry = {};
                std::snprintf(entry.path,sizeof entry.path,
                    "%s\\Microsoft\\Windows\\CurrentVersion\\Internet Settings\\%s\\0",prefix,group);
                entry.type = 4;
                entry.name = name;
                std::memcpy(entry.text,value.p,4);
            }
        }
    };
    settings(hive.child(hive.root,"Policies"),"Software\\Policies");
    settings(hive.root,"Software");
    const auto common = hive.child(explorer,"Shell Folders");
    constexpr char userFolders[] = "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\User Shell Folders";
    field(common,userFolders,"Common Start Menu","C:\\Documents and Settings\\All Users\\Start Menu");
    field(common,userFolders,"Common Programs","C:\\Documents and Settings\\All Users\\Start Menu\\Programs");
    const auto classes = hive.child(hive.root,"Classes");
    const auto executables = hive.child(classes,"exefile");
    field(hive.child(classes,".exe"),"Software\\Classes\\.exe","","exefile");
    field(executables,"Software\\Classes\\exefile","");
    field(hive.child(executables,"DefaultIcon"),"Software\\Classes\\exefile\\DefaultIcon","");
    field(hive.child(hive.child(hive.child(executables,"shell"),"open"),"command"),
          "Software\\Classes\\exefile\\shell\\open\\command","","\"%1\" %*");
    const auto panels = hive.child(classes,"cplfile");
    field(hive.child(classes,".cpl"),"Software\\Classes\\.cpl","","cplfile");
    field(panels,"Software\\Classes\\cplfile","");
    field(hive.child(hive.child(hive.child(panels,"shell"),"cplopen"),"command"),
          "Software\\Classes\\cplfile\\shell\\cplopen\\command","",
          "rundll32.exe shell32.dll,Control_RunDLL \"%1\",%*");
    // Let ShellExecute substitute the document path using the installed
    // verb. Accept only XP's local Notepad associations after expansion.
    struct TextFile { const char *ext, *type; };
    for (const auto &doc : {TextFile{".txt","txtfile"}, {".log","txtfile"},
                            {".ini","inifile"}, {".inf","inffile"}}) {
        char path[96];
        std::snprintf(path,sizeof path,"Software\\Classes\\%s",doc.ext);
        field(hive.child(classes,doc.ext),path,"",doc.type);
    }
    for (const char *name : {"txtfile","inifile","inffile"}) {
        const auto type = hive.child(classes,name);
        char path[96];
        std::snprintf(path,sizeof path,"Software\\Classes\\%s",name);
        field(type,path,"");
        std::snprintf(path,sizeof path,"Software\\Classes\\%s\\DefaultIcon",name);
        field(hive.child(type,"DefaultIcon"),path,"");
        std::snprintf(path,sizeof path,"Software\\Classes\\%s\\shell\\open\\command",name);
        field(hive.child(hive.child(hive.child(type,"shell"),"open"),"command"),path,"",
              "C:\\WINDOWS\\system32\\notepad.exe %1");
    }
    if (imaging)
        field(version,"Software\\Microsoft\\Windows\\CurrentVersion","WallPaperDir","C:\\WINDOWS\\Web\\Wallpaper");
    auto paths = hive.child(version,"App Paths");
    field(hive.child(paths,"pinball.exe"),
          "Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\pinball.exe","",
          "C:\\Program Files\\Windows NT\\Pinball\\pinball.exe");
    const auto folder = hive.child(classes,"Folder");
    field(folder,"Software\\Classes\\Folder","");
    field(hive.child(folder,"DefaultIcon"),"Software\\Classes\\Folder\\DefaultIcon","");
    const auto verbs = hive.child(folder,"shell");
    field(hive.child(hive.child(verbs,"open"),"command"),"Software\\Classes\\Folder\\shell\\open\\command","",
          "C:\\WINDOWS\\Explorer.exe /idlist,%I,%L");
    field(hive.child(hive.child(verbs,"explore"),"command"),"Software\\Classes\\Folder\\shell\\explore\\command","",
          "C:\\WINDOWS\\Explorer.exe /e,/idlist,%I,%L");
    // Without the Folder verb flags SHELL32 launches explorer.exe instead
    // of passing the target PIDL to the active browser's IShellBrowser.
    for (const char *verb : {"open","explore"}) {
        const View key = hive.child(verbs,verb);
        for (const char *name : {"BrowserFlags","ExplorerFlags"}) {
            const View value = hive.value(key,name,4);
            if (value.n != 4 || profile.shell_count >= sizeof profile.shell / sizeof(Entry)) continue;
            auto &entry = profile.shell[profile.shell_count++];
            std::snprintf(entry.path,sizeof entry.path,"Software\\Classes\\Folder\\shell\\%s",verb);
            entry.name = name;
            entry.type = 4;
            std::memcpy(entry.text,value.p,4);
        }
    }
    // Keep the XP image handler binding limited to installed still-image
    // types. The COM dispatcher loads only the known System32 provider.
    if (imaging) {
        for (const char *ext : {".bmp",".gif",".jpg",".jpeg",".jpe",".jfif",".png",".tif",".tiff",".ico"}) {
            char path[160];
            std::snprintf(path,sizeof path,"Software\\Classes\\%s",ext);
            field(hive.child(classes,ext),path,"PerceivedType","image");
        }
        // ShellExecute supplies the selected path to XP's own image viewer.
        // Accept only the installed association and the exact System32 verb.
        for (const auto &photo : {TextFile{".jpg","jpegfile"},{".jpeg","jpegfile"},{".jpe","jpegfile"},
                                  {".jfif","pjpegfile"},{".png","pngfile"},{".bmp","Paint.Picture"},
                                  {".gif","giffile"},{".tif","TIFImage.Document"},{".tiff","TIFImage.Document"}}) {
            char path[96];
            std::snprintf(path,sizeof path,"Software\\Classes\\%s",photo.ext);
            field(hive.child(classes,photo.ext),path,"",photo.type);
        }
        for (const char *name : {"jpegfile","pjpegfile","pngfile","Paint.Picture","giffile","TIFImage.Document"}) {
            const auto type = hive.child(classes,name);
            char path[96];
            std::snprintf(path,sizeof path,"Software\\Classes\\%s",name);
            field(type,path,"");
            std::snprintf(path,sizeof path,"Software\\Classes\\%s\\shell\\open\\command",name);
            field(hive.child(hive.child(hive.child(type,"shell"),"open"),"command"),path,"",
                  "rundll32.exe C:\\WINDOWS\\system32\\shimgvw.dll,ImageView_Fullscreen %1");
        }
        const auto image = hive.child(hive.child(classes,"SystemFileAssociations"),"image");
        constexpr char iid[] = "{BB2E617C-0920-11D1-9A0B-00C04FC2D6C1}";
        field(hive.child(hive.child(image,"shellex"),iid),
              "Software\\Classes\\SystemFileAssociations\\image\\shellex\\{BB2E617C-0920-11D1-9A0B-00C04FC2D6C1}",
              "","{3F30C968-480A-4C6C-862D-EFC0897BB84B}");
    }
    const auto links = hive.child(classes,"lnkfile");
    field(hive.child(classes,".lnk"),"Software\\Classes\\.lnk","");
    for (const char *name : {"","NeverShowExt","IsShortcut"})
        field(links,"Software\\Classes\\lnkfile",name);
    field(hive.child(links,"CLSID"),"Software\\Classes\\lnkfile\\CLSID","");
    field(hive.child(hive.child(links,"shellex"),"IconHandler"),
          "Software\\Classes\\lnkfile\\shellex\\IconHandler","");
    const auto space = hive.child(hive.child(explorer,"Desktop"),"NameSpace");
    const auto ids = hive.child(classes,"CLSID");
    // XP's own SHELL32 builds the New submenu and Recycle Bin commands.
    // Project only specific registrations present in this XP installation.
    const auto directory = hive.child(classes,"Directory");
    const auto background = hive.child(hive.child(directory,"Background"),"shellex");
    field(hive.child(hive.child(background,"ContextMenuHandlers"),"New"),
          "Software\\Classes\\Directory\\Background\\shellex\\ContextMenuHandlers\\New","",
          "{D969A300-E7FF-11D0-A93B-00A0C90F2719}");
    auto handler = [&](const char *clsid, const char *group, const char *id) {
        const auto key = hive.child(hive.child(ids,clsid),"shellex");
        if (!hive.child(hive.child(key,group),id).n ||
            profile.shell_count == sizeof profile.shell / sizeof(Entry)) return;
        Entry &entry = profile.shell[profile.shell_count];
        entry = {};
        const int n = std::snprintf(entry.path,sizeof entry.path,
            "Software\\Classes\\CLSID\\%s\\shellex\\%s\\%s",clsid,group,id);
        if (n > 0 && unsigned(n) < sizeof entry.path) ++profile.shell_count;
    };
    constexpr char bin[] = "{645FF040-5081-101B-9F08-00AA002F954E}";
    handler(bin,"ContextMenuHandlers",bin);
    handler(bin,"PropertySheetHandlers",bin);
    handler("{450D8FBA-AD25-11D0-98A8-0800361B1103}","PropertySheetHandlers",
            "{4a7ded0a-ad25-11d0-98a8-0800361b1103}");
    const auto documents = hive.child(hive.child(ids,"{4a7ded0a-ad25-11d0-98a8-0800361b1103}"),
                                      "InProcServer32");
    constexpr char server[] =
        "Software\\Classes\\CLSID\\{4a7ded0a-ad25-11d0-98a8-0800361b1103}\\InProcServer32";
    field(documents,server,"","C:\\WINDOWS\\system32\\mydocs.dll");
    field(documents,server,"ThreadingModel","Apartment");
    // SHELL32 opens MruLongList by its registered server. XP itself
    // writes and orders RecentDocs and builds the shortcuts in CSIDL_RECENT.
    const auto mru = hive.child(hive.child(ids,"{53bd6b4e-3780-4693-afc3-7161c2f3ee9c}"),
                                "InProcServer32");
    constexpr char recentServer[] =
        "Software\\Classes\\CLSID\\{53bd6b4e-3780-4693-afc3-7161c2f3ee9c}\\InprocServer32";
    field(mru,recentServer,"","C:\\WINDOWS\\system32\\shdocvw.dll");
    field(mru,recentServer,"ThreadingModel","Apartment");
    // These two marker keys let XP's own Shell Link provide the default
    // verb for a shortcut. Never import arbitrary extension handlers.
    constexpr char link[] = "{00021401-0000-0000-C000-000000000046}";
    // The Recent menu resolves the document behind a link via IShellLink.
    const auto shortcut = hive.child(hive.child(classes,".lnk"),"ShellEx");
    for (const char *iid : {"{000214F9-0000-0000-C000-000000000046}",
                            "{000214EE-0000-0000-C000-000000000046}"}) {
        char path[96];
        std::snprintf(path,sizeof path,"Software\\Classes\\.lnk\\ShellEx\\%s",iid);
        field(hive.child(shortcut,iid),path,"",link);
    }
    const auto handlers = hive.child(hive.child(links,"shellex"),"ContextMenuHandlers");
    const auto extensions = hive.child(hive.child(ids,link),"shellex");
    if (hive.child(handlers,link).n && hive.child(extensions,"MayChangeDefaultMenu").n &&
        profile.shell_count + 2 <= sizeof profile.shell / sizeof(Entry)) {
        for (const char *marker : {
                "Software\\Classes\\lnkfile\\shellex\\ContextMenuHandlers\\{00021401-0000-0000-C000-000000000046}",
                "Software\\Classes\\CLSID\\{00021401-0000-0000-C000-000000000046}\\shellex\\MayChangeDefaultMenu"}) {
            auto &entry = profile.shell[profile.shell_count++];
            entry = {};
            std::strcpy(entry.path,marker);
        }
    }
    for (const char *id : {
            "{00021401-0000-0000-C000-000000000046}", // Shortcut
            "{20D04FE0-3AEA-1069-A2D8-08002B30309D}", // Computer
            "{208D2C60-3AEA-1069-A2D7-08002B30309D}", // Network Places
            "{450D8FBA-AD25-11D0-98A8-0800361B1103}", // Documents
            "{645FF040-5081-101B-9F08-00AA002F954E}", // Recycle Bin
            "{21EC2020-3AEA-1069-A2DD-08002B30309D}", // Control Panel
            "{2227A280-3AEA-1069-A2DE-08002B30309D}", // Printers
            "{2559A1F0-21D7-11D4-BDAF-00C04F60B9F0}", // Search
            "{2559A1F1-21D7-11D4-BDAF-00C04F60B9F0}", // Help
            "{2559A1F3-21D7-11D4-BDAF-00C04F60B9F0}"  // Run
        }) {
        char path[160];
        std::snprintf(path,sizeof path,"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Desktop\\NameSpace\\%s",id);
        field(hive.child(space,id),path,"");
        const auto cls = hive.child(ids,id);
        std::snprintf(path,sizeof path,"Software\\Classes\\CLSID\\%s",id);
        field(cls,path,"");
        field(cls,path,"LocalizedString");
        const auto icon = hive.child(cls,"DefaultIcon");
        std::snprintf(path,sizeof path,"Software\\Classes\\CLSID\\%s\\DefaultIcon",id);
        for (const char *name : {"","empty","full"}) field(icon,path,name);
        std::snprintf(path,sizeof path,"Software\\Classes\\CLSID\\%s\\ShellFolder",id);
        for (const char *name : {"Attributes","CallForAttributes","WantsForParsing"})
            field(hive.child(cls,"ShellFolder"),path,name);
    }
    FolderOptions(hive,explorer,profile,field);
}

inline bool Software(const Bytes &data, XpNt::Profile &profile, bool imaging = false)
{
    const Hive hive(data);
    auto key = hive.child(hive.child(hive.child(hive.root,"Microsoft"),"Windows NT"),"CurrentVersion");
    if (!key.n) return false;
    auto get = [&](const char *name) { return hive.copy(key,name,profile,XpNt::Profile::current); };
    auto &v = profile.version;
    const char *version = get("CurrentVersion"), *build = get("CurrentBuildNumber");
    if (!version || std::strcmp(version,"5.1") || !build || std::strcmp(build,"2600")) return false;
    v.major = 5; v.minor = 1; v.build = 2600;
    if (const char *sp = get("CSDVersion")) {
        if (std::strlen(sp) < sizeof v.service_pack) std::strcpy(v.service_pack,sp);
        unsigned level = 0;
        if (std::sscanf(sp,"Service Pack %2u",&level) == 1) v.sp_major = static_cast<unsigned short>(level);
    }
    const char *name = get("ProductName");
    if (name && std::strstr(name,"Home")) v.suite |= 0x0200;
    for (const char *field : {"RegisteredOwner","RegisteredOrganization","ProductId","SystemRoot",
                              "CurrentType","CurrentBuild","BuildLab","PathName","SourcePath"})
        get(field);
    // The XP Start panel resolves these commands by CLSID. Import only
    // their display names. Do not replace any of the guest's COM servers.
    const auto commands = hive.child(hive.child(hive.root,"Classes"),"CLSID");
    profile.display = DisplayPages(hive,commands);
    ShellDefaults(hive,profile,imaging);
    for (const char *clsid : {"{2559A1F0-21D7-11D4-BDAF-00C04F60B9F0}",
                              "{2559A1F1-21D7-11D4-BDAF-00C04F60B9F0}",
                              "{2559A1F3-21D7-11D4-BDAF-00C04F60B9F0}"}) {
        char path[96];
        std::snprintf(path,sizeof path,"Software\\Classes\\CLSID\\%s",clsid);
        hive.copy(hive.child(commands,clsid),"",profile,path);
    }
    return true;
}

// APPWIZ enumerates HKLM's Uninstall branch. Only expose visible records
// and plain display text. An uninstall value is a presence test here,
// never a source of commands to execute or import.
inline void InstalledPrograms(const Hive &hive, XpNt::Profile &profile)
{
    auto list = hive.root;
    for (const char *name : {"Microsoft","Windows","CurrentVersion","Uninstall"})
        list = hive.child(list,name);
    profile.program_count = 0;
    unsigned budget = 4096;
    hive.children(list,[&](View key) {
        if (!budget || profile.program_count == sizeof profile.programs/sizeof *profile.programs) return true;
        --budget;
        if (key.dword(36)>256 || hive.value(key,"SystemComponent",4).dword(0) ||
            (!hive.value(key,"UninstallString",1).n && !hive.value(key,"UninstallString",2).n)) return false;
        XpNt::Profile::Program entry{};
        const unsigned stride = key.word(2)&32 ? 1 : 2, length = key.word(72);
        if (!length || length%stride || length/stride >= sizeof entry.key) return false;
        for (unsigned i=0; i<length; i+=stride) {
            const unsigned c = stride==1 ? key.p[76+i] : key.word(76+i);
            if (c<32 || c>255 || c=='\\' || c=='/') return false;
            entry.key[i/stride] = char(c);
        }
        auto label = [&](const char *field, auto &dest) {
            const auto text = hive.value(key,field,1);
            if (text.n<4 || text.n%2 || text.n/2>sizeof dest ||
                text.word(text.n-2) || text.word(0)=='@') return false;
            for (unsigned i=0; i<text.n-2; i+=2) {
                const unsigned c = text.word(i);
                if (c<32) { dest[0] = 0; return false; }
                dest[i/2] = c<128 || (c>=160 && c<256) ? char(c) : '?';
            }
            return true;
        };
        if (!label("DisplayName",entry.name)) return false;
        label("DisplayVersion",entry.version);
        label("Publisher",entry.publisher);
        entry.size_kb = hive.value(key,"EstimatedSize",4).dword(0);
        profile.programs[profile.program_count++] = entry;
        return false;
    });
}

// Decode only SCM configuration, never service-specific Parameters or
// Security subkeys. Paths here are strings for QueryServiceConfig. They
// are never interpreted as host paths or as commands.
inline void Services(const Hive &hive, View services)
{
    using namespace XpNt;
    service_count = 0;
    unsigned remaining = 4096;
    hive.children(services,[&](View key) {
        if (!remaining || service_count == sizeof XpNt::services/sizeof(Service)) return true;
        --remaining;
        if (key.dword(36) > 256) return false;
        auto number = [&](const char *name, unsigned fallback) {
            const View v = hive.value(key,name,4);
            return v.n == 4 ? v.dword(0) : fallback;
        };
        Service s{};
        s.type = number("Type",0);
        s.start = number("Start",~0u);
        const unsigned base = s.type & ~0x100u;
        if (s.start > 4 || !base || base > 32 || (base & (base-1)) ||
            (s.type != base && base < 16)) return false;
        const unsigned bytes = key.word(72), stride = (key.word(2)&32) ? 1 : 2;
        if (!bytes || bytes%stride || bytes/stride >= sizeof s.name) return false;
        for (unsigned i=0; i<bytes; i+=stride) {
            unsigned ch = stride == 1 ? key.p[76+i] : key.word(76+i);
            if (ch < 32 || ch > 255 || ch == '\\' || ch == '/') return false;
            s.name[i/stride] = char(ch);
        }
        for (unsigned i=0; i<service_count; ++i)
            if (!strcasecmp(s.name,XpNt::services[i].name)) return false;
        s.error = number("ErrorControl",1);
        s.tag = number("Tag",0);
        auto copy = [&](const char *name, auto &dest) {
            auto data = hive.value(key,name,1);
            if (!data.n) data = hive.value(key,name,2); // REG_EXPAND_SZ
            if ((data.n&1) || data.n/2 > sizeof dest) return;
            for (unsigned i=0; i<data.n/2; ++i) {
                const unsigned c = data.word(2*i);
                if (!c) return;
                if (i+1 >= sizeof dest) { dest[0] = 0; return; }
                dest[i] = c < 128 || (c >= 160 && c < 256) ? char(c) : '?';
            }
        };
        copy("DisplayName",s.display);
        copy("Description",s.description);
        copy("ImagePath",s.path);
        copy("Group",s.group);
        copy("ObjectName",s.account);
        // QueryServiceConfig represents service and load-order group
        // dependencies in a single MULTI_SZ, with '+' on group names.
        unsigned pos = 0;
        auto dependencies = [&](const char *name, bool groups) {
            const auto list = hive.value(key,name,7);
            if ((list.n&1) || list.n/2 > sizeof s.dependencies) return false;
            for (unsigned i=0; i<list.n/2 && list.word(i*2); ) {
                if (pos+2 >= sizeof s.dependencies) return false;
                if (groups) s.dependencies[pos++] = '+';
                while (i<list.n/2 && list.word(i*2)) {
                    const auto ch = list.word(i*2);
                    if (pos+2 >= sizeof s.dependencies || ch > 255) return false;
                    s.dependencies[pos++] = char(ch);
                    ++i;
                }
                if (i == list.n/2) return false;
                ++i;
                ++pos;
            }
            return true;
        };
        if (dependencies("DependOnService",false) && dependencies("DependOnGroup",true))
            XpNt::services[service_count++] = s;
        return false;
    });
}

inline void System(const Bytes &data, XpNt::Profile &profile)
{
    XpNt::service_count = 0;
    XpNt::computer_name[0] = 0;
    const Hive hive(data);
    const auto select = hive.value(hive.child(hive.root,"Select"),"Current",4);
    const auto number = select.dword(0);
    if (!number || number > 999) return;
    char key[20];
    std::snprintf(key,sizeof key,"ControlSet%03u",number);
    const auto current = hive.child(hive.root,key);
    auto control = hive.child(current,"Control");
    hive.copy(hive.child(control,"ProductOptions"),"ProductType",profile,XpNt::Profile::options);
    const auto computer = hive.child(hive.child(control,"ComputerName"),"ComputerName");
    if (const char *name = hive.copy(computer,"ComputerName",profile,XpNt::Profile::computer))
        if (std::strlen(name) < sizeof XpNt::computer_name) std::strcpy(XpNt::computer_name,name);
    Services(hive,hive.child(current,"Services"));
    HardwareProfile(hive,control,profile);
    const auto csd = hive.value(hive.child(control,"Windows"),"CSDVersion",4);
    if (csd.n == 4) {
        profile.version.sp_major = (csd.dword(0)>>8) & 255;
        profile.version.sp_minor = csd.dword(0) & 255;
    }
}
}
