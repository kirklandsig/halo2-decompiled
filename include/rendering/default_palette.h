/* The default palette holds 256 surface normals packed as colors. Each pixel of a bitmap in
   _bitmap_format_palette_normals stores an index into this palette.
   The renderer sets the default palette on all four texture stages at startup and when loading
   lightmap palettes. Ending the lightmap pass restores it on stage 0. */

#ifndef DEFAULT_PALETTE_H
#define DEFAULT_PALETTE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "xtl.h"

/* The device palette the renderer builds from g_bitmap_normal_palette_table. */
struct s_default_palette
{
	D3DPalette *palette;
};

CHECK_OFFSET(s_default_palette, palette, 0x0);
CHECK_SIZE(s_default_palette, 0x4);

extern s_default_palette g_default_palette;

#endif
