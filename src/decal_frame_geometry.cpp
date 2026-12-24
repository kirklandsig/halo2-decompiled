// @flags /O2 /arch:SSE /Gr
/* The texture and the size of a decal that shows one frame of a sprite sequence. */

#include "base_definitions.h"
#include "globals.h"

/* the fields of the decal tag that are read here; bitmap_index names the bitmap group with the sprites */
struct s_decal_sprite_definition
{
	word flags;
	byte unknown02[0x8c - 2];
	long bitmap_index;
	byte unknown90[0xa4 - 0x90];
	real pixels_per_unit;
};

/* One sprite: its part of the bitmap, in fractions of the bitmap's size, and the point that lies on the
   decal's center, measured from the corner of that part. */
struct s_decal_sprite_frame
{
	short bitmap_index;
	byte unknown02[6];
	box2f bounds;
	point2f origin;
};

struct s_decal_sprite_sequence
{
	byte unknown00[0x34];
	long frame_count;
	s_decal_sprite_frame *frames;
};

struct s_decal_bitmap_size
{
	byte unknown00[4];
	short width;
	short height;
	byte unknown08[0x74 - 8];
};

struct s_decal_bitmap_group
{
	byte unknown00[0x3c];
	long sequence_count;
	s_decal_sprite_sequence *sequences;
	long bitmap_count;
	s_decal_bitmap_size *bitmaps;
};

// Gets the part of the bitmap that a sprite frame shows and the rectangle it covers around the decal's
// center. The size is scale / pixels_per_unit for each pixel of the bitmap. With flag 0x100 of the definition
// the height is also multiplied by the frame's width over its height and by the bitmap's height over its
// width. Returns false when the decal has no such frame.
// @retail 0x17cb00
bool decal_compute_frame_rectangles(s_decal_sprite_definition const *definition, short sequence_index, short frame_index,
	real scale, box2f *texture_bounds, box2f *position_bounds)
{
	if (definition->bitmap_index != NONE)
	{
		s_decal_bitmap_group *group = (s_decal_bitmap_group *)g_tag_instances[definition->bitmap_index & 0xffff].bytes;

		if (sequence_index < group->sequence_count)
		{
			s_decal_sprite_sequence *sequence = &group->sequences[sequence_index];

			if (frame_index < sequence->frame_count)
			{
				s_decal_sprite_frame *frame = &sequence->frames[frame_index];

				if (frame->bitmap_index < group->bitmap_count)
				{
					s_decal_bitmap_size *bitmap = &group->bitmaps[frame->bitmap_index];
					real aspect = 1.0f;

					*texture_bounds = frame->bounds;
					if (definition->flags & 0x100)
					{
						aspect = (frame->bounds.x1 - frame->bounds.x0) / (frame->bounds.y1 - frame->bounds.y0);
						aspect *= (real)bitmap->height / (real)bitmap->width;
					}

					real factor = scale / definition->pixels_per_unit;
					real width = (real)bitmap->width * factor;
					real height = (real)bitmap->height * factor * aspect;

					position_bounds->x0 = (0.0f - frame->origin.x) * width;
					position_bounds->x1 = (frame->bounds.x1 - frame->origin.x - frame->bounds.x0) * width;
					position_bounds->y0 = (0.0f - frame->origin.y) * height;
					position_bounds->y1 = (frame->bounds.y1 - frame->origin.y - frame->bounds.y0) * height;
					return true;
				}
			}
		}
	}
	return false;
}
