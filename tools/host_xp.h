// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// XP installs an NT kernel and an NTFS filesystem. Never hand that disk to
// the Windows 9x folder importer or point the importer at the user's NeoMe.
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace HostXP {
inline std::string Start(const std::filesystem::path &contents, const std::filesystem::path &home,
                         bool setup_monitor = false)
{
    namespace fs = std::filesystem;
    const auto root = home / "neoXP";
    const auto disk = root / "WindowsXP.raw";
    const auto iso = root / "WindowsXP.iso";
    const auto qemu = contents / "MacOS/qemu-system-i386";
    const auto firmware = contents / "Resources/pc-bios";
    if (access(qemu.c_str(), X_OK) || access((firmware / "bios-256k.bin").c_str(), R_OK))
        return "The neoXP app is missing its PC emulator or firmware.";
    std::error_code error;
    const bool cd = fs::is_regular_file(iso, error) && !access(iso.c_str(), R_OK);
    if (!fs::exists(disk, error)) {
        if (!cd) return "Copy your bootable Windows XP CD image to " + iso.string() + " and reopen neoXP.";
        // Exclusive creation protects an existing guest, even on simultaneous launches.
        const int fd = open(disk.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
        if (fd < 0) return "Cannot create " + disk.string() + ". " + strerror(errno);
        if (ftruncate(fd, 8LL * 1024 * 1024 * 1024)) {
            const std::string message = strerror(errno);
            close(fd);
            unlink(disk.c_str());
            return "Cannot allocate the Windows XP disk. " + message;
        }
        close(fd);
    }
    if (!fs::is_regular_file(disk, error) || fs::is_symlink(disk, error) || access(disk.c_str(), R_OK | W_OK))
        return "Cannot open " + disk.string() + " as a writable virtual disk.";

    // The hard disk comes first so Setup reboots into the copied files.
    // Only fixed, relative filenames go into QEMU's comma-separated drive options.
    if (chdir(root.c_str())) return "Cannot open " + root.string();
    std::vector<std::string> args{
        qemu.string(), "-L", firmware.string(), "-name", "neoXP",
        "-machine", "pc,accel=tcg", "-cpu", "qemu32", "-smp", "1", "-m", "512",
        "-display", "cocoa", "-vga", "cirrus", "-rtc", "base=localtime",
        "-nic", "none", "-usb", "-device", "usb-tablet",
        "-audiodev", "coreaudio,id=snd", "-device", "ES1370,audiodev=snd",
        "-drive", "file=WindowsXP.raw,format=raw,if=ide,index=0", "-boot", cd ? "order=cd" : "order=c"
    };
    if (cd) args.insert(args.end(), {"-cdrom", "WindowsXP.iso"});
    // Opt-in local control for checking Setup over SSH. Never expose a TCP monitor.
    if (setup_monitor) {
        struct stat dir{};
        if (stat(".", &dir) || dir.st_uid != getuid() || (dir.st_mode & 0077))
            return "The setup monitor requires a private ~/neoXP folder (mode 700).";
        umask(0077);
        args.insert(args.end(), {"-qmp", "unix:setup.sock,server=on,wait=off"});
    }
    std::vector<char *> argv;
    for (auto &arg : args) argv.push_back(arg.data());
    argv.push_back(nullptr);
    execv(qemu.c_str(), argv.data());
    return std::string("Cannot start Windows XP. ") + strerror(errno);
}
} // namespace HostXP
