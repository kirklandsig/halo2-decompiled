/* BITMAP_SEQUENCES.H: the parts of a bitmap tag that the interface's bitmap
   widgets read: its sequences, each sequence's sprites, and the bitmaps */

#ifndef BITMAP_SEQUENCES_H
#define BITMAP_SEQUENCES_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_bitmap_sprite
{
	short bitmap_index;
	byte unknown02[6];
	box2f bounds;
	byte unknown18[8];
};

struct s_bitmap_sequence
{
	byte unknown00[0x20];
	short first_bitmap;
	short bitmap_count;
	byte unknown24[0x10];
	long sprite_count;
	s_bitmap_sprite *sprites;
};

struct s_bitmap_dimensions
{
	byte unknown00[4];
	short width;
	short height;
	byte unknown08[0x74 - 8];
};

struct s_bitmap_sequence_tag_view
{
	byte unknown00[0x3c];
	long sequence_count;
	s_bitmap_sequence *sequences;
	long bitmap_count;
	s_bitmap_dimensions *bitmaps;
};

#endif
