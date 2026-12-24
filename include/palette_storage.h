#ifndef PALETTE_STORAGE_H
#define PALETTE_STORAGE_H
// The default device palette, made from g_bitmap_normal_palette_table when the renderer starts and set on all
// four texture stages. It is put back on a stage that no longer needs a lightmap palette.

#include <stddef.h>
#include "base_definitions.h"
#include "xtl.h"

struct s_palette_storage
{
    D3DPalette * palette;
};

extern s_palette_storage g_palette_storage;
typedef char assert_palette_offset_0[(offsetof(s_palette_storage, palette) == 0x0) ? 1 : -1];

typedef char assert_palette_size[(sizeof(s_palette_storage) == 0x4) ? 1 : -1];

#endif
