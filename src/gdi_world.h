// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace Gdi {
// XP DirectUI scrolls its off-screen paint DC with a translation in MM_TEXT.
// Keep the 9x entry points separate and reject other affine transforms.
struct WorldTransform {
    float xx = 1, xy = 0, yx = 0, yy = 1, x = 0, y = 0;
};
static_assert(sizeof(WorldTransform) == 24, "XFORM");

unsigned SetGraphicsMode(unsigned dc, unsigned mode);
bool GetWorldTransform(unsigned dc, WorldTransform &out);
bool ModifyWorldTransform(unsigned dc, const WorldTransform &matrix, unsigned operation);
}
