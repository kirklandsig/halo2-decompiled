#ifndef PALETTE_CACHE_STORAGE_H
#define PALETTE_CACHE_STORAGE_H
// The device palettes of the current level's lightmaps. lightmap_palettes_load fills them and
// lightmap_palette_select sets one on a texture stage.

#include "layout_checks.h"
#include "base_definitions.h"
#include "xtl.h"

enum { k_lightmap_palette_limit = 32 };

struct s_palette_cache_storage
{
    D3DPalette palettes[k_lightmap_palette_limit];
};

extern s_palette_cache_storage g_palette_cache_storage;
CHECK_OFFSET(s_palette_cache_storage, palettes, 0x0);

CHECK_SIZE(s_palette_cache_storage, 0x180);

#endif
