// @flags /O2 /Ob1 /Gr
/* BITMAP_TAG_LOOKUPS.CPP: bitmap group lookups */

#include "base_definitions.h"
#include "globals.h"

struct s_bitmap_element
{
	byte unknown00[0x74];
};

struct bitmap_sequence
{
	byte unknown00[0x20];
	short first_bitmap_index;
	short bitmap_count;
	byte unknown24[0x10];
	long frame_count;
	byte *frames;
};

struct s_bitmap_tag
{
	byte unknown00[0x3c];
	long sequence_count;
	bitmap_sequence *sequences;
	long bitmap_count;
	s_bitmap_element *bitmaps;
};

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

// Gets the index of the image that shows a frame of a sequence of a bitmap tag.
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
				bitmap_sequence *sequence = &group->sequences[sequence_index % group->sequence_count];
				if (sequence->bitmap_count > 0)
				{
					result = frame_index % sequence->bitmap_count + sequence->first_bitmap_index;
				}
				else if (sequence->frame_count)
				{
					result = *(short *)(sequence->frames + (frame_index << 5));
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
