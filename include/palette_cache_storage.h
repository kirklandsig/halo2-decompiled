#ifndef PALETTE_CACHE_STORAGE_H
#define PALETTE_CACHE_STORAGE_H
// The device palettes of the current level's lightmaps, 32 at most. lightmap_palettes_load fills them and
// lightmap_palette_select sets one on a texture stage.

#include <stddef.h>
#include "base_definitions.h"
#include "xtl.h"

struct s_palette_cache_storage
{
    D3DPalette palettes[32];
};

extern s_palette_cache_storage g_palette_cache_storage;
typedef char assert_palette_cache_offset_0[(offsetof(s_palette_cache_storage, palettes) == 0x0) ? 1 : -1];

typedef char assert_palette_cache_size[(sizeof(s_palette_cache_storage) == 0x180) ? 1 : -1];

#endif
