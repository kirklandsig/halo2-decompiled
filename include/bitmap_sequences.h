/* The parts of a bitmap tag that the HUD and the interface read to draw a picture of it: its sequences, the
   sprites of each sequence, and the size of each bitmap. */

#ifndef BITMAP_SEQUENCES_H
#define BITMAP_SEQUENCES_H

#include "base_definitions.h"
#include "real_math_types.h"

/* a part of a bitmap; the bounds are texture coordinates, 0 to 1 for the whole bitmap */
struct s_bitmap_sprite
{
	short bitmap_index;
	byte unknown02[6];
	box2f bounds;
	byte unknown18[8];
};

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
