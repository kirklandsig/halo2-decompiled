// @flags /O2 /arch:SSE /Gr
/* The texture and the size of a decal that shows one frame of a sprite sequence. */

#include "base_definitions.h"
#include "globals.h"
#include "decal_frame_geometry.h"
#include "decal_records.h"
#include "bitmap_sequences.h"

// Returns true if it writes the frame's texture bounds and a position rectangle around its pivot.
// The sequence index, frame index and sprite's bitmap index must be nonnegative.
// Placement falls back to the whole texture on failure.
// With height scaling, the sprite's height divided by its width is the square of the bitmap's ratio.
// @retail 0x17cb00
bool decal_compute_frame_rectangles(s_decal_tag_settings const *definition, short sequence_index, short frame_index,
	real radius, box2f *texture_bounds, box2f *position_bounds)
{
	if (definition->bitmap_tag_index != NONE)
	{
		s_bitmap_tag *group = g_tag_instances[definition->bitmap_tag_index & k_tag_index_mask].bitmap;

		if (sequence_index < group->sequence_count)
		{
			s_bitmap_sequence *sequence = &group->sequences[sequence_index];

			if (frame_index < sequence->sprite_count)
			{
				s_bitmap_sprite *frame = &sequence->sprites[frame_index];

				if (frame->bitmap_index < group->bitmap_count)
				{
					s_bitmap_element *bitmap = &group->bitmaps[frame->bitmap_index];
					real height_scale = 1.0f;

					*texture_bounds = frame->bounds;
					if (definition->flags & k_decal_scale_height_by_aspect_flag)
					{
						height_scale = (frame->bounds.x1 - frame->bounds.x0) / (frame->bounds.y1 - frame->bounds.y0);
						height_scale *= (real)bitmap->height / (real)bitmap->width;
					}

					real units_per_pixel = radius / definition->pixels_per_unit;
					real width = (real)bitmap->width * units_per_pixel;
					real height = (real)bitmap->height * units_per_pixel * height_scale;

					position_bounds->x0 = (0.0f - frame->pivot.x) * width;
					position_bounds->x1 = (frame->bounds.x1 - frame->pivot.x - frame->bounds.x0) * width;
					position_bounds->y0 = (0.0f - frame->pivot.y) * height;
					position_bounds->y1 = (frame->bounds.y1 - frame->pivot.y - frame->bounds.y0) * height;
					return true;
				}
			}
		}
	}
	return false;
}
