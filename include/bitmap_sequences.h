/* The parts of a bitmap tag that the HUD and the interface read to draw a picture of it: its sequences, the
   sprites of each sequence, and the size of each bitmap. */

#ifndef BITMAP_SEQUENCES_H
#define BITMAP_SEQUENCES_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

struct D3DResource;

/* One bitmap. Its flags: 1 both sides are powers of two, 2 compressed in blocks of 4 by 4 pixels, 4
   palettized (format 17), 8 swizzled, 0x100 allocated at run time, 0x800 allocated without memory for its
   pixels. mipmap_count does not count the full size level. */
/* s_bitmap_element::flags */
enum
{
	/* The texture is a linear one: its coordinates count pixels and do not run from 0 to 1. */
	k_bitmap_linear_flag = 0x10
};

struct s_bitmap_element
{
	dword signature;
	short width;
	short height;
	char depth;
	byte more_flags;
	short type;
	short format;
	union { word flags; byte low_flags; };
	short registration_point[2];
	short mipmap_count;
	byte unknown16[0x34 - 0x16];
	long level_sizes[3];
	byte unknown40[0x10];
	D3DResource *resource;
	void *base_address;
	byte unknown58[0x74 - 0x58];
};
CHECK_SIZE(s_bitmap_element, 0x74);
CHECK_OFFSET(s_bitmap_element, registration_point, 0x10);
CHECK_OFFSET(s_bitmap_element, signature, 0x0);
CHECK_OFFSET(s_bitmap_element, width, 0x4);
CHECK_OFFSET(s_bitmap_element, height, 0x6);
CHECK_OFFSET(s_bitmap_element, depth, 0x8);
CHECK_OFFSET(s_bitmap_element, type, 0xa);
CHECK_OFFSET(s_bitmap_element, format, 0xc);
CHECK_OFFSET(s_bitmap_element, flags, 0xe);
CHECK_OFFSET(s_bitmap_element, low_flags, 0xe);
CHECK_OFFSET(s_bitmap_element, mipmap_count, 0x14);
CHECK_OFFSET(s_bitmap_element, level_sizes, 0x34);
CHECK_OFFSET(s_bitmap_element, resource, 0x50);
CHECK_OFFSET(s_bitmap_element, base_address, 0x54);

/* a part of a bitmap; the bounds are texture coordinates, 0 to 1 for the whole bitmap */
struct s_bitmap_sprite
{
	short bitmap_index;
	byte unknown02[6];
	box2f bounds;
	byte unknown18[8];
};
CHECK_SIZE(s_bitmap_sprite, 0x20);
CHECK_OFFSET(s_bitmap_sprite, bitmap_index, 0x0);
CHECK_OFFSET(s_bitmap_sprite, bounds, 0x8);

/* a sequence shows its sprites if it has any, and else a run of whole bitmaps */
struct s_bitmap_sequence
{
	byte unknown00[0x20];
	short first_bitmap;
	short bitmap_count;
	byte unknown24[0x10];
	long sprite_count;
	s_bitmap_sprite *sprites;
};
CHECK_SIZE(s_bitmap_sequence, 0x3c);
CHECK_OFFSET(s_bitmap_sequence, first_bitmap, 0x20);
CHECK_OFFSET(s_bitmap_sequence, bitmap_count, 0x22);
CHECK_OFFSET(s_bitmap_sequence, sprite_count, 0x34);
CHECK_OFFSET(s_bitmap_sequence, sprites, 0x38);

struct s_bitmap_tag
{
	byte unknown00[0x3c];
	long sequence_count;
	s_bitmap_sequence *sequences;
	long bitmap_count;
	s_bitmap_element *bitmaps;
};
CHECK_SIZE(s_bitmap_tag, 0x4c);
CHECK_OFFSET(s_bitmap_tag, sequence_count, 0x3c);
CHECK_OFFSET(s_bitmap_tag, sequences, 0x40);
CHECK_OFFSET(s_bitmap_tag, bitmap_count, 0x44);
CHECK_OFFSET(s_bitmap_tag, bitmaps, 0x48);

#endif
