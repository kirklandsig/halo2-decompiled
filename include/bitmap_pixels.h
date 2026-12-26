/* Pixel addresses, sizes and colors for bitmaps in memory, and allocation of runtime bitmaps. */

#ifndef BITMAP_PIXELS_H
#define BITMAP_PIXELS_H

#include "base_definitions.h"

enum
{
	k_bitmap_normal_palette_count = 256
};

struct s_bitmap_element;
struct point2f;

extern dword g_bitmap_normal_palette_table[k_bitmap_normal_palette_count];

/* Ignores null. Releases the texture and also frees the pixels and bitmap for a runtime allocation. */
void __fastcall bitmap_release_texture_and_memory(s_bitmap_element *bitmap);

/* Gets the number of bits per pixel of a bitmap format, or 0 for NONE. */
short __fastcall bitmap_format_bit_count(short format);

/* Includes all slices or cube faces and rounds compressed dimensions up to whole blocks. */
long __fastcall bitmap_count_bytes_all_levels(s_bitmap_element const *bitmap);

/* Returns bytes per row at the given level (zero is full size). For compressed bitmaps, averages
   the bytes of a block over its four rows. */
long __fastcall bitmap_get_row_size(s_bitmap_element const *bitmap, short mipmap_index);

/* Returns a flat bitmap or null if its record cannot be allocated. If pixel allocation fails or
   k_bitmap_without_pixels_flag is set, base_address is null. */
s_bitmap_element *__fastcall bitmap_allocate_at_run_time(
	short width, short height, short mipmap_count, short format, word flags);

/* Returns the address of a pixel in a mipmap level of a flat bitmap. The levels follow each other from the
   largest on, and those of a compressed bitmap take at least 4 pixels a side. */
void *__fastcall bitmap_locate_pixel(s_bitmap_element const *bitmap, short mipmap_index, short column, short row);

/* Samples the nearest pixel at wrapping coordinates on the first slice or face. Detail runs from
   0 for the smallest level to 1 for full size. Returns opaque white without pixel data. */
dword __fastcall bitmap_sample_color(s_bitmap_element const *bitmap, point2f const *uv, real detail);

#endif
