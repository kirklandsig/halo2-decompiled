/* How the renderer packs texture dimensions and formats, interleaves rows and columns in memory,
   and counts the smaller images in a mipmap chain. */

#ifndef BITMAP_LAYOUT_H
#define BITMAP_LAYOUT_H

#include "base_definitions.h"

/* A texture's format word has 9 in its low bits, 4 for a cube, the number of dimensions from bit 4, the device's
   format from bit 8, the number of levels from bit 16 and the logarithms of the width, the height and the depth from
   bits 20, 24 and 28. A linear texture has its sizes in the word Size instead. */
enum
{
	k_texture_format_base = 9,
	k_texture_format_cube = 4,
	k_texture_format_flat_base = 0x29,  /* two dimensions */
	k_texture_format_linear_base = 0x10029,  /* and one level */

	/* the device's formats of render targets: 32-bit colors and depth */
	k_device_format_color = 6,
	k_device_format_color_linear = 0x12,
	k_device_format_depth_linear = 0x2e,

	/* the device's formats for the colors of bitmaps with k_bitmap_has_own_color_format_flag */
	k_device_format_own_color = 0x33,
	k_device_format_own_color_linear = 0x36,
};

/* Packs a flat texture's format word. Here mipmap_count includes the full image. For nonlinear textures
   the dimension exponents round up and start at one. */
dword __fastcall texture_pack_format(bool linear, bool is_depth, dword mipmap_count, long width, long height);

/* Writes the column and row contributions to offsets[0] and offsets[1]. Their sum is the pixel index. */
void __fastcall bitmap_get_swizzled_offsets(short width, short column, short row, short height, dword *offsets);

/* Counts levels below full size, up to maximum_levels. Linear textures and dimensions that are not
   powers of two give zero. Compressed widths and heights count blocks. */
short __fastcall bitmap_get_mipmap_count(
	short width, short height, short depth, short format, bool linear, short maximum_levels);

#endif
