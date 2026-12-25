// @flags /O2 /Ob1 /Gr
/* Finds an image of a bitmap tag, by its index or by a frame of one of the tag's sequences. */

#include "bitmap_sequences.h"
#include "base_definitions.h"
#include "globals.h"
#include "bitmap_tag_lookups.h"

// Gets an image of a bitmap tag by its index, or null if the index is out of range.
// @retail 0x137550
struct s_bitmap_element *bitmap_tag_get_bitmap(long group_index, short bitmap_index)
{
	s_bitmap_tag *group = g_tag_instances[group_index & 0xffff].group;
	s_bitmap_element *result = 0;
	if (group && bitmap_index >= 0 && bitmap_index < group->bitmap_count)
	{
		result = &group->bitmaps[bitmap_index];
	}
	return result;
}

// A missing tag gives NONE and a tag without sequences gives image 0. Nonnegative sequence indices wrap.
// A run of whole images takes priority and wraps the frame index. Otherwise the frame table is indexed
// without a bounds check. If the sequence yields no image, the frame index itself is used.
// @retail 0x137590
long bitmap_tag_get_sequence_bitmap_index(long group_index, short frame_index, short sequence_index)
{
	long result = NONE;
	if (group_index != NONE)
	{
		s_bitmap_tag *group = g_tag_instances[group_index & 0xffff].group;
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
// @retail 0x137610
struct s_bitmap_element *bitmap_tag_get_sequence_bitmap(long group_index, short sequence_index, short frame_index)
{
	s_bitmap_element *result = 0;
	long bitmap_index = bitmap_tag_get_sequence_bitmap_index(group_index, frame_index, sequence_index);
	if (bitmap_index != NONE)
	{
		s_bitmap_tag *group = g_tag_instances[group_index & 0xffff].group;
		if (bitmap_index >= 0 && bitmap_index < group->bitmap_count)
		{
			result = &group->bitmaps[bitmap_index];
		}
	}
	return result;
}
