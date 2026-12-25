/* How bitmaps are laid out in memory: the format word of a texture header, the place of a pixel in a
   swizzled bitmap, where the bits of its column and row are interleaved, and the number of mipmap
   levels. */

#ifndef BITMAP_LAYOUT_H
#define BITMAP_LAYOUT_H

#include "base_definitions.h"

/* Packs the format word of a texture header. format is the number of mipmap levels, and alternate stands
   for depth instead of color. */
dword __fastcall texture_pack_format(bool linear, bool alternate, dword format, long width, long height);

void __fastcall bitmap_get_swizzled_offsets(short width, short x, short y, short height, dword *out);
short __fastcall bitmap_get_mipmap_count(
	short width, short height, short depth, short format, bool linear, short maximum_levels);

#endif
