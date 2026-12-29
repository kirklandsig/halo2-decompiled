// @flags /O2 /Ob1 /Gr
/* Finds an image of a bitmap tag, by its index or by a frame of one of the tag's sequences.
   A sequence can list whole images or sprites, which select regions within images.
   Begin at bitmap_tag_get_sequence_bitmap, which takes both steps from a frame to its image. */

#include "bitmap_sequences.h"
#include "globals.h"
#include "tag_links.h"
#include "bitmap_tag_lookups.h"

// Gets an image of a bitmap tag, or null if the tag has no data or bitmap_index is out of range.
// Requires a valid bitmap_tag_index.
// @retail 0x137550
struct s_bitmap_element *bitmap_tag_get_bitmap(long bitmap_tag_index, short bitmap_index)
{
	s_bitmap_tag *bitmap_tag = g_tag_instances[bitmap_tag_index & k_tag_index_mask].bitmap;
	s_bitmap_element *result = 0;
	if (bitmap_tag && bitmap_index >= 0 && bitmap_index < bitmap_tag->bitmap_count)
	{
		result = &bitmap_tag->bitmaps[bitmap_index];
	}
	return result;
}

// Gets the bitmap index for a frame of a sequence. A missing tag gives NONE and a tag without sequences gives 0.
// Nonnegative sequence indices wrap. Whole images take priority over sprites and wrap nonnegative frame indices.
// Sprites require a valid frame index. If the sequence gives NONE, the frame index selects the bitmap.
// @retail 0x137590
long bitmap_tag_get_sequence_bitmap_index(long bitmap_tag_index, short frame_index, short sequence_index)
{
	long result = NONE;
	if (bitmap_tag_index != NONE)
	{
		s_bitmap_tag *bitmap_tag = g_tag_instances[bitmap_tag_index & k_tag_index_mask].bitmap;
		if (bitmap_tag)
		{
			if (bitmap_tag->sequence_count > 0)
			{
				s_bitmap_sequence *sequence = &bitmap_tag->sequences[sequence_index % bitmap_tag->sequence_count];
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
struct s_bitmap_element *bitmap_tag_get_sequence_bitmap(long bitmap_tag_index, short sequence_index, short frame_index)
{
	s_bitmap_element *result = 0;
	long bitmap_index = bitmap_tag_get_sequence_bitmap_index(bitmap_tag_index, frame_index, sequence_index);
	if (bitmap_index != NONE)
	{
		s_bitmap_tag *bitmap_tag = g_tag_instances[bitmap_tag_index & k_tag_index_mask].bitmap;
		if (bitmap_index >= 0 && bitmap_index < bitmap_tag->bitmap_count)
		{
			result = &bitmap_tag->bitmaps[bitmap_index];
		}
	}
	return result;
}
