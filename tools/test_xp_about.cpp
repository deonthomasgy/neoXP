// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic labels and controls only. No guest installation required.
#include "xp_about.h"
#include <cassert>

int main()
{
    char license[] = "See the <A>agreement</A> for terms.";
    XpAbout::LicenseLabel(license);
    assert(!strcmp(license, "See the agreement for terms."));
    char partial[] = "<A>incomplete";
    XpAbout::LicenseLabel(partial);
    assert(!strcmp(partial, "<A>incomplete"));
    DialogResource::Template dialog{};
    dialog.width = 275;
    dialog.height = 200;
    strcpy(dialog.title, "About %s");
    auto add = [&](unsigned id, const char *text) {
        auto &item = dialog.items[dialog.count++];
        item.class_id = id == 1 ? 128 : 130;
        item.id = id;
        strcpy(item.title, text);
    };
    add(13568, "Application %s");
    add(13579, "");
    add(XpAbout::LicenseControl, "");
    add(13575, "");
    add(13576, "");
    add(13571, "");
    add(1, "OK");
    XpNt::version.build = 1234;
    strcpy(XpNt::version.service_pack, "Test");
    assert(XpAbout::Prepare(dialog, "Editor", 256));
    assert(!strcmp(dialog.title, "About Editor"));
    assert(dialog.count == 5);
    assert(!strcmp(dialog.items[0].title, "Application Editor"));
    assert(!strcmp(dialog.items[1].title, "Version 5.1 (Build 1234: Test)"));
    assert(!strcmp(dialog.items[2].title, "1024 KB"));
    assert(dialog.items[3].id == 1);
    assert(dialog.items[4].id == XpAbout::BannerControl);
    // Unknown layouts and oversized labels fail without launching a dialog.
    assert(!XpAbout::Prepare(dialog, "Editor", 256));
    char small[8] = "a%sz";
    assert(!XpAbout::Substitute(small, "123456"));
    assert(!strcmp(small, "a%sz"));
    assert(XpAbout::Substitute(small, "%04d"));
    assert(!strcmp(small, "a%04dz"));
    unsigned header[10] = {40, 413, 72};
    auto dib = reinterpret_cast<const unsigned char *>(header);
    assert(!XpAbout::ValidBanner(dib, sizeof header - 1));
    assert(!XpAbout::ValidBanner(dib, 65537));
    assert(XpAbout::ValidBanner(dib, sizeof header));
    header[1] = ~0u;
    assert(!XpAbout::ValidBanner(dib, sizeof header));
    puts("PASS XP About dialog labels, version, control filtering and banner bounds");
}
