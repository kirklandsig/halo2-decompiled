// @flags /O2 /Ob1 /Gr
/* Finds an image of a bitmap tag, by its index or by a frame of one of the tag's sequences.
   The low word of group_index selects the tag slot. A sequence can list whole images or
   sprites, which select regions within images. */

#include "bitmap_sequences.h"
#include "globals.h"
#include "tag_links.h"
#include "bitmap_tag_lookups.h"

// Gets an image of a bitmap tag, or null for an empty slot or an out-of-range index.
// Requires a valid group_index.
// @retail 0x137550
struct s_bitmap_element *bitmap_tag_get_bitmap(long group_index, short bitmap_index)
{
	s_bitmap_tag *group = g_tag_instances[group_index & k_tag_index_mask].bitmap;
	s_bitmap_element *result = 0;
	if (group && bitmap_index >= 0 && bitmap_index < group->bitmap_count)
	{
		result = &group->bitmaps[bitmap_index];
	}
	return result;
}

// Gets the bitmap index for a frame of a sequence. A missing tag gives NONE and a tag without sequences gives 0.
// Nonnegative sequence indices wrap. Whole images take priority over sprites and wrap nonnegative frame indices.
// Sprites require a valid frame index. If the sequence gives NONE, the frame index selects the bitmap.
// @retail 0x137590
long bitmap_tag_get_sequence_bitmap_index(long group_index, short frame_index, short sequence_index)
{
	long result = NONE;
	if (group_index != NONE)
	{
		s_bitmap_tag *group = g_tag_instances[group_index & k_tag_index_mask].bitmap;
		if (group)
		{
			if (group->sequence_count > 0)
			{
				s_bitmap_sequence *sequence = &group->sequences[sequence_index % group->sequence_count];
				if (sequence->bitmap_count > 0)
				{
					result = frame_index % sequence->bitmap_count + sequence->first_bitmap;
				}
				else if (sequence->sprite_count)
				{
					result = sequence->sprites[frame_index].bitmap_index;
				}
				if (result == NONE)
				{
					result = frame_index;
				}
			}
			else
			{
				result = 0;
			}
		}
	}
	return result;
}

// Gets the image that shows a frame of a sequence of a bitmap tag, or null.
// The caller gives the sequence first. The index lookup takes the frame first.
// @retail 0x137610
struct s_bitmap_element *bitmap_tag_get_sequence_bitmap(long group_index, short sequence_index, short frame_index)
{
	s_bitmap_element *result = 0;
	long bitmap_index = bitmap_tag_get_sequence_bitmap_index(group_index, frame_index, sequence_index);
	if (bitmap_index != NONE)
	{
		s_bitmap_tag *group = g_tag_instances[group_index & k_tag_index_mask].bitmap;
		if (bitmap_index >= 0 && bitmap_index < group->bitmap_count)
		{
			result = &group->bitmaps[bitmap_index];
		}
	}
	return result;
}
