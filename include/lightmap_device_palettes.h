/* The loaded structure's lightmap palettes. The renderer selects one for a texture stage. */

#ifndef LIGHTMAP_DEVICE_PALETTES_H
#define LIGHTMAP_DEVICE_PALETTES_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "xtl.h"

enum { k_lightmap_palette_limit = 32 };

/* lightmap_palettes_load builds up to k_lightmap_palette_limit device palettes.
   Their colors stay in the lightmap tag. */
struct s_lightmap_device_palettes
{
	D3DPalette palettes[k_lightmap_palette_limit];
};

CHECK_OFFSET(s_lightmap_device_palettes, palettes, 0x0);
CHECK_SIZE(s_lightmap_device_palettes, 0x180);

extern s_lightmap_device_palettes g_lightmap_device_palettes;

#endif
