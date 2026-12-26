/* The renderer sets the default palette on all four texture stages at startup and restores it
   when a stage no longer needs a lightmap palette. */

#ifndef PALETTE_STORAGE_H
#define PALETTE_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "xtl.h"

/* The device palette the renderer builds from g_bitmap_normal_palette_table. */
struct s_palette_storage
{
	D3DPalette *palette;
};

CHECK_OFFSET(s_palette_storage, palette, 0x0);
CHECK_SIZE(s_palette_storage, 0x4);

extern s_palette_storage g_palette_storage;

#endif
