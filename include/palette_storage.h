#ifndef PALETTE_STORAGE_H
#define PALETTE_STORAGE_H
// The default device palette, made from g_bitmap_normal_palette_table when the renderer starts and set on all
// four texture stages. It is put back on a stage that no longer needs a lightmap palette.

#include "layout_checks.h"
#include "base_definitions.h"
#include "xtl.h"

struct s_palette_storage
{
    D3DPalette * palette;
};

extern s_palette_storage g_palette_storage;
CHECK_OFFSET(s_palette_storage, palette, 0x0);

CHECK_SIZE(s_palette_storage, 0x4);

#endif
