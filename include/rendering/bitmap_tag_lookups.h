/* Finds an image of a bitmap tag, by its index or by a frame of one of the tag's sequences. */

#ifndef BITMAP_TAG_LOOKUPS_H
#define BITMAP_TAG_LOOKUPS_H

struct s_bitmap_element;

/* Returns the image at bitmap_index in the bitmap tag, or null for a null tag or an out-of-range index.
   bitmap_tag_index is the index of the bitmap tag and must be valid. This lookup uses its low 16 bits even
   for NONE. */
struct s_bitmap_element *__fastcall bitmap_tag_get_bitmap(long bitmap_tag_index, short bitmap_index);

/* Returns the bitmap index for a frame of a sequence. Use nonnegative indices. The sequence index
   wraps and a run of whole images takes priority over sprites. Only a run wraps the frame index.
   Supply a valid sprite index otherwise. An empty sequence or a NONE image falls back to frame_index.
   A tag without sequences gives image 0 and a missing tag gives NONE. */
long __fastcall bitmap_tag_get_sequence_bitmap_index(long bitmap_tag_index, short frame_index, short sequence_index);

/* Returns the image for a frame of a sequence, or null for a missing tag or an out-of-range image index.
   This takes sequence_index before frame_index, the opposite order from the index lookup above. */
struct s_bitmap_element *__fastcall bitmap_tag_get_sequence_bitmap(
	long bitmap_tag_index, short sequence_index, short frame_index);

#endif
