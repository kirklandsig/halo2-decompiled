/* Works with the pixels of bitmaps in memory: the sizes of formats and mipmap levels, the address of a
   pixel, reading a pixel as a 32-bit color or a palette index, and allocating bitmaps at run time. */

#ifndef BITMAP_PIXELS_H
#define BITMAP_PIXELS_H

#include "base_definitions.h"

struct s_bitmap_element;
struct point2f;

/* Releases the texture of a bitmap and, if it was created at run time, frees its pixels and itself. */
void __fastcall bitmap_release_texture_and_memory(s_bitmap_element *bitmap);

/* Gets the number of bits per pixel of a bitmap format, or 0 if there is no format. */
short __fastcall bitmap_format_bit_count(short format);

long __fastcall bitmap_count_bytes_all_levels(s_bitmap_element const *bitmap);

/* For compressed bitmaps the row size averages the bytes of a block over its four rows. */
long __fastcall bitmap_get_row_size(s_bitmap_element const *bitmap, short mipmap_index);

/* Allocates a flat bitmap. With k_bitmap_without_pixels_flag or a failed pixel allocation,
   the bitmap still comes back with a null base_address. */
s_bitmap_element *__fastcall bitmap_allocate_at_run_time(
	short width, short height, short mipmap_count, short format, word flags);

/* Returns the address of a pixel in a mipmap level of a flat bitmap. The levels follow each other from the
   largest on, and those of a compressed bitmap take at least 4 pixels a side. */
void *__fastcall bitmap_locate_pixel(s_bitmap_element const *bitmap, short mipmap_index, short column, short row);

/* Samples the nearest pixel at wrapping texture coordinates on the first slice or face. */
dword __fastcall bitmap_sample_color(s_bitmap_element const *bitmap, point2f const *uv, real detail);

enum
{
	k_bitmap_normal_palette_count = 256
};
extern dword g_bitmap_normal_palette_table[k_bitmap_normal_palette_count];

#endif
