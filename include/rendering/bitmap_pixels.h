/* Pixel addresses, sizes and colors for bitmaps in memory, and allocation of runtime bitmaps. */

#ifndef BITMAP_PIXELS_H
#define BITMAP_PIXELS_H

#include "base_definitions.h"

#define k_pixel32_rgb_mask 0xffffff

enum
{
	k_bitmap_normal_palette_count = 256
};

struct s_bitmap_element;
struct point2f;

/* Normal vectors packed as colors. Only the last entry is transparent. */
extern dword g_bitmap_normal_palette_table[k_bitmap_normal_palette_count];

/* Releases the texture and also frees the pixels and bitmap for a runtime allocation. Ignores null. */
void __fastcall bitmap_release_texture_and_memory(s_bitmap_element *bitmap);

/* Gets the number of bits per pixel of a bitmap format, or 0 for NONE. */
short __fastcall bitmap_format_bit_count(short format);

/* Counts the bytes of the full image and all its smaller mipmap levels. Includes all slices or cube faces
   and rounds compressed dimensions up to whole blocks. */
long __fastcall bitmap_count_bytes_all_levels(s_bitmap_element const *bitmap);

/* Returns bytes per row at the given level (zero is full size). For compressed bitmaps, averages
   the bytes of a block over its four rows. */
long __fastcall bitmap_get_row_size(s_bitmap_element const *bitmap, short mipmap_index);

/* Returns a flat bitmap or null if its record cannot be allocated. mipmap_count counts the smaller
   levels below the full image. If pixel allocation fails or
   k_bitmap_without_pixels_flag is set, base_address is null. */
s_bitmap_element *__fastcall bitmap_allocate_at_run_time(
	short width, short height, short mipmap_count, short format, word flags);

/* Computes a pixel's byte address in a flat bitmap with consecutive rows and level 0 first.
   Swizzled images interleave the bits of the column and row to form the pixel index.
   For swizzled or compressed pixels use column and row zero to find the level's start.
   The pixel layout is decoded separately. */
void *__fastcall bitmap_locate_pixel(s_bitmap_element const *bitmap, short mipmap_index, short column, short row);

/* Samples the nearest pixel at wrapping coordinates on the first slice or face. Detail runs from
   0 for the smallest level to 1 for full size, rounded to the nearest level. Returns a palette index
   for _bitmap_format_palette, a packed color otherwise, and opaque white without pixel data.
   For compressed images, set level_sizes[0] to the number of bytes available at base_address. */
dword __fastcall bitmap_sample_color(s_bitmap_element const *bitmap, point2f const *uv, real detail);

#endif
