/* Finds an image of a bitmap tag, by its index or by a frame of one of the tag's sequences. */

#ifndef BITMAP_TAG_LOOKUPS_H
#define BITMAP_TAG_LOOKUPS_H

struct s_bitmap_element;

/* Gets an image of a bitmap tag by its index, or null if the index is out of range. */
struct s_bitmap_element *__fastcall bitmap_tag_get_bitmap(long group_index, short bitmap_index);

/* Use nonnegative indices. The sequence wraps and a run of whole images takes priority over sprites.
   Only a run wraps the frame. Supply a valid sprite index otherwise. An empty sequence or a NONE image
   falls back to frame_index. A tag without sequences gives image 0 and a missing tag gives NONE. */
long __fastcall bitmap_tag_get_sequence_bitmap_index(long group_index, short frame_index, short sequence_index);

/* Gets the image that shows a frame of a sequence of a bitmap tag, or null. */
struct s_bitmap_element *__fastcall bitmap_tag_get_sequence_bitmap(
	long group_index, short sequence_index, short frame_index);

#endif
