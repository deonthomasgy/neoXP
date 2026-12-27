// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string.h>
#include <strings.h>
#include <string>
#include "xp_display.h"
#include "xp_runtime.h"

namespace XpCompat
{
inline constexpr char Rundll[] = "C:\\WINDOWS\\system32\\rundll32.exe";
inline constexpr char Verifier[] = "C:\\WINDOWS\\system32\\verclsid.exe";
inline constexpr char Connections[] = "C:\\WINDOWS\\system32\\ncpa.cpl";
inline constexpr char Control[] = "C:\\WINDOWS\\system32\\control.exe";
inline constexpr char TimeDate[] = "C:\\WINDOWS\\system32\\timedate.cpl";
inline constexpr char AppWiz[] = "C:\\WINDOWS\\system32\\appwiz.cpl";
inline constexpr char Installer[] = "C:\\WINDOWS\\system32\\msi.dll";
inline constexpr char Winver[] = "C:\\WINDOWS\\system32\\winver.exe";
inline constexpr char Pinball[] = "C:\\Program Files\\Windows NT\\Pinball\\PINBALL.EXE";

// Only the Windows helpers and their short command names are aliases.
// A program with the same name outside Windows keeps its explicit path.
inline const char *InstalledHelper(const char *path)
{
    if (!path) return nullptr;
    if (!strcasecmp(path,"rundll32.exe") || !strcasecmp(path,"C:\\WINDOWS\\rundll32.exe")) return Rundll;
    if (!strcasecmp(path,"control.exe") || !strcasecmp(path,"C:\\WINDOWS\\control.exe")) return Control;
    return nullptr;
}

inline bool SystemLauncher(const char *path)
{
    return path && (!strcasecmp(path,Rundll) || !strcasecmp(path,Control));
}

inline bool Launcher(const char *path)
{
    return path && (!strcasecmp(path,Rundll) || !strcasecmp(path,"C:\\WINDOWS\\rundll32.exe"));
}

// My Computer sends a bare SYSDM.CPL. The Control Panel folder sends
// the full path of the System icon it enumerated. Preserve quoting and
// the optional page name or index. Other applets keep their paths.
inline std::string PanelCommand(const char *exe, const char *line)
{
    if (!line || !exe || !Launcher(exe)) return {};
    const char *p = line + strspn(line," \t");
    if (*p == '"') {
        p = strchr(p+1,'"');
        if (!p) return {};
        ++p;
    } else p += strcspn(p," \t");
    p += strspn(p," \t");
    // XP Explorer qualifies its Shell32 path. RunDLL32 first needs the
    // native Control_RunDLL entry point, then loads XP's actual applet
    // with the corresponding shell libraries.
    const char *shell = p;
    constexpr char system[] = "C:\\WINDOWS\\system32\\";
    if (!strncasecmp(p,system,sizeof system-1)) p += sizeof system-1;
    const char *verb = p;
    constexpr char launch[] = "shell32.dll,Control_RunDLL";
    if (strncasecmp(p,launch,sizeof launch-1)) return {};
    p += sizeof launch-1;
    if (*p == 'A' || *p == 'a') ++p;
    if (!*p || !strspn(p," \t")) return {};
    p += strspn(p," \t");
    const bool quoted = *p == '"';
    if (quoted) ++p;
    const char *start = p;
    constexpr char compatibility[] = "C:\\WINDOWS\\SYSTEM\\";
    if (!strncasecmp(p,compatibility,sizeof compatibility-1)) p += sizeof compatibility-1;
    else if (verb != shell && !strncasecmp(p,system,sizeof system-1)) p += sizeof system-1;
    constexpr char panel[] = "sysdm.cpl";
    constexpr char display[] = "desk.cpl";
    constexpr char connections[] = "ncpa.cpl";
    constexpr char clock[] = "timedate.cpl";
    constexpr char programs[] = "appwiz.cpl";
    const char *end = XpRuntime::standalone && !strncasecmp(p,clock,sizeof clock-1) ? p + sizeof clock-1 :
                      XpRuntime::standalone && !strncasecmp(p,programs,sizeof programs-1) ? p + sizeof programs-1 :
                      XpRuntime::standalone && !strncasecmp(p,connections,sizeof connections-1) ? p + sizeof connections-1 :
                      !strncasecmp(p,panel,sizeof panel-1) ? p + sizeof panel-1 :
                      XpDisplay::available && !strncasecmp(p,display,sizeof display-1) ? p + sizeof display-1 : nullptr;
    if (!end) return {};
    if (quoted && *end++ != '"') return {};
    if (*end && !strchr(", \t",*end)) return {};
    return std::string(line,shell) + std::string(verb,start) + system + p;
}

inline bool Notepad(const char *path)
{
    return !strcasecmp(path, "C:\\WINDOWS\\notepad.exe") ||
           !strcasecmp(path, "C:\\WINDOWS\\system32\\notepad.exe");
}

// Installed programs that can share the guest's own MSVCRT and launch
// directly from Explorer. All paths are resolved on the mounted drive.
inline bool DesktopProgram(const char *path)
{
    return path && (Notepad(path) || !strcasecmp(path,Pinball) || !strcasecmp(path,Winver) ||
                    !strcasecmp(path,"C:\\WINDOWS\\system32\\calc.exe") ||
                    !strcasecmp(path,"C:\\WINDOWS\\system32\\winmine.exe"));
}

// Limit XP-specific imports to programs from the imported Windows tree.
inline bool Program(const char *path)
{
    if (!path) return false;
    constexpr char directory[] = "C:\\WINDOWS\\SYSTEM32\\";
    return !strncasecmp(path, directory, sizeof directory - 1) ||
           !strcasecmp(path, "C:\\WINDOWS\\explorer.exe") ||
           Notepad(path);
}

// Only these XP libraries have been checked alongside the shell, both
// control panels and the compatibility COM and Automation implementations.
inline bool PreferInstalledLibrary(const char *program, const char *library)
{
    return Program(program) && library &&
           (!strcasecmp(library,"cabinet.dll") || !strcasecmp(library,"imagehlp.dll"));
}

inline unsigned DialogArguments(const char *name)
{
    if (!name) return 0;
    if (!strcmp(name, "GetOpenFileNameW") || !strcmp(name, "GetSaveFileNameW")) return 1;
    if (!strcmp(name, "FindTextW") || !strcmp(name, "ReplaceTextW")) return 1;
    if (!strcmp(name, "GetFileTitleW")) return 3;
    return 0;
}
}
