/* A character of the font cache, and its link to the ring of characters that are drawn into the font
   bitmap. */

#ifndef FONT_CACHE_CHARACTERS_H
#define FONT_CACHE_CHARACTERS_H

#include "base_definitions.h"
#include "data_array.h"
#include "font_render_cache.h"

/* The header of a character in the font cache file. Width and height are in pixels and at most 128. The size
   of the stored pixels is in bytes. */
struct s_font_character_header
{
	word advance_width;
	word pixels_size;
	short width;
	short height;
	/* From the pen to the left edge of the picture, and from the line up to its top edge, in pixels. */
	short bearing_x;
	short bearing_y;
	dword pixels_offset;
};

struct s_font_character_key
{
	long font_index;
	long character;
};

/* A character of a font. The two ready flags are set when the file read that fills header_offset or header is
   done, and task is that read. */
struct s_font_character
{
	short salt;
	word unknown02;
	s_font_character_key key;
	bool volatile header_offset_ready;
	bool volatile header_ready;
	byte unknown0e[2];
	long state;
	long task;
	long header_offset;
	s_font_character_header header;
	long pixels_index;
	long last_used_frame;
	long render_index;
};

/* The ready state covers the header only. A separate read loads the pixels. */
enum
{
	_font_character_state_none,
	_font_character_state_reading_header_offset,
	_font_character_state_header_offset_ready,
	_font_character_state_reading_header,
	_font_character_state_ready,
};

extern s_record_pool *g_font_glyph_records;

static inline s_font_render_entry *font_render_entry_get(long index)
{
	return &g_glyphs_storage.entries[index];
}

static inline s_font_character *font_character_at_index(long character_index)
{
	return (s_font_character *)(g_font_glyph_records->data + (character_index & 0xffff) * sizeof(s_font_character));
}

/* Returns NULL until the header has been checked. */
static inline s_font_character_header *font_cache_character_get_header(long character_index)
{
	s_font_character_header *header = NULL;
	s_font_character *character = font_character_at_index(character_index);

	if (character->state == _font_character_state_ready)
		header = &character->header;
	return header;
}

/* Returns NONE if the character index is NONE or the character has no slot in the bitmap. */
static inline long font_cache_character_render_index_get(long character_index)
{
	long render_index = NONE;

	if (character_index != NONE)
		render_index = font_character_at_index(character_index)->render_index;
	return render_index;
}

/* Frees a ring entry: its character no longer counts as drawn in the font bitmap. */
static inline void font_render_entry_clear(long index)
{
	if (index != NONE)
	{
		long character_index = font_render_entry_get(index)->character_index;

		if (character_index != NONE)
			font_character_at_index(character_index)->render_index = NONE;
		font_render_entry_get(index)->character_index = NONE;
	}
}

#endif
