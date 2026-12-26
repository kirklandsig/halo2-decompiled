/* The loaded structure's lightmap palettes. The renderer selects one for a texture stage. */

#ifndef PALETTE_CACHE_STORAGE_H
#define PALETTE_CACHE_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "xtl.h"

enum { k_lightmap_palette_limit = 32 };

/* lightmap_palettes_load builds up to k_lightmap_palette_limit device palettes.
   Their colors stay in the lightmap tag. */
struct s_palette_cache_storage
{
	D3DPalette palettes[k_lightmap_palette_limit];
};

CHECK_OFFSET(s_palette_cache_storage, palettes, 0x0);
CHECK_SIZE(s_palette_cache_storage, 0x180);

extern s_palette_cache_storage g_palette_cache_storage;

#endif
