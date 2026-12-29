/* How the renderer packs texture dimensions and formats and counts the smaller images in a mipmap chain.
   A swizzled texture interleaves column and row bits to form the pixel index. A linear texture stores
   rows one after another. */

#ifndef BITMAP_LAYOUT_H
#define BITMAP_LAYOUT_H

#include "base_definitions.h"

/* The format word is the Format field of a texture header (D3DTexture). Bits 0 and 3 are always set, which gives
   the base of 9. Bit 2 is also set for a cube. The dimension count starts at bit 4,
   the device format at bit 8 and the level count at bit 16. The base 2 logarithms of width, height
   and depth start at bits 20, 24 and 28. Linear textures store dimensions and row pitch
   in the header's Size field. */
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

	/* The device's formats for the 32-bit colors of bitmaps with k_bitmap_has_own_color_format_flag. Nothing in this
	   source shows how they divide the 32 bits, so the names say only whose formats they are. */
	k_device_format_own_color = 0x33,
	k_device_format_own_color_linear = 0x36,
};

/* The device's formats for the other colors of bitmaps, with separate codes for linear and swizzled images. The two
   palette formats share a code, as do the two formats with two color channels. */
enum
{
	k_device_format_alpha_8 = 0x19,
	k_device_format_gray_8 = 0,
	k_device_format_alpha_gray_8 = 1,
	k_device_format_alpha_8_gray_8 = 0x1a,
	k_device_format_red_5_green_6_blue_5 = 5,
	k_device_format_alpha_1_color_5 = 2,
	k_device_format_alpha_4_color_4 = 4,
	k_device_format_color_no_alpha = 7,
	k_device_format_dxt1 = 0xc,
	k_device_format_dxt3 = 0xe,
	k_device_format_dxt5 = 0xf,
	k_device_format_palette = 0xb,
	k_device_format_two_channels = 0x28,

	k_device_format_alpha_8_linear = 0x1f,
	k_device_format_gray_8_linear = 0x13,
	k_device_format_alpha_gray_8_linear = 0x1b,
	k_device_format_alpha_8_gray_8_linear = 0x20,
	k_device_format_red_5_green_6_blue_5_linear = 0x11,
	k_device_format_alpha_1_color_5_linear = 0x10,
	k_device_format_alpha_4_color_4_linear = 0x1d,
	k_device_format_color_no_alpha_linear = 0x1e,
	k_device_format_two_channels_linear = 0x17
};

/* Packs a flat texture's format word. Here mipmap_count includes the full image. For nonlinear textures
   the dimension exponents round up and start at one. */
dword __fastcall texture_pack_format(bool linear, bool is_depth, dword mipmap_count, long width, long height);

/* Writes the column and row bits to offsets[0] and offsets[1]. OR them to get the pixel index.
   The bits alternate until the shorter dimension runs out, then the longer one supplies the rest. */
void __fastcall bitmap_get_swizzled_offsets(short width, short column, short row, short height, dword *offsets);

/* Counts levels below full size, up to maximum_levels.
   Pass width and height in pixels and depth in slices. The largest dimension sets the count,
   using 4 by 4 blocks for compressed images. Linear textures and dimensions that are not powers
   of two give zero. */
short __fastcall bitmap_get_mipmap_count(
	short width, short height, short depth, short format, bool linear, short maximum_levels);

#endif
