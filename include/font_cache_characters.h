/* a character of the font cache (src/font_character_loading.cpp) and the entry it has in the ring of characters
   drawn into the font bitmap (font_render_cache.h) */

#ifndef FONT_CACHE_CHARACTERS_H
#define FONT_CACHE_CHARACTERS_H

#include "base_definitions.h"
#include "data_array.h"
#include "font_render_cache.h"

/* the header of a character in the font cache file */
struct s_font_character_header
{
	word unknown00;
	word pixels_size;
	short width;
	short height;
	byte unknown08[4];
	dword pixels_offset;
};

struct s_font_character_key
{
	long font_index;
	long character;
};

/* a character (0x38 bytes) */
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

enum
{
	_font_character_state_none,
	_font_character_state_reading_header_offset,
	_font_character_state_header_offset_ready,
	_font_character_state_reading_header,
	_font_character_state_ready,
};

extern s_record_pool *g_54d574;

#define FONT_CHARACTER(datum_index) (&((s_font_character *)g_54d574->data)[(datum_index) & 0xffff])

/* an entry of the ring of characters drawn into the font bitmap */
static inline s_font_render_entry *font_render_entry_get(long index)
{
	return &g_4b62b0[index];
}

static inline s_font_character *font_character_at_index(long character_index)
{
	return (s_font_character *)(g_54d574->data + (character_index & 0xffff) * sizeof(s_font_character));
}

/* the character's header, once it is read */
static inline s_font_character_header *font_cache_character_get_header(long character_index)
{
	s_font_character_header *header = NULL;
	s_font_character *character = font_character_at_index(character_index);

	if (character->state == _font_character_state_ready)
		header = &character->header;
	return header;
}

/* the ring entry a character is drawn in (NONE when there is no character or it is not in the ring) */
static inline long font_cache_character_render_index_get(long character_index)
{
	long render_index = NONE;

	if (character_index != NONE)
		render_index = font_character_at_index(character_index)->render_index;
	return render_index;
}

/* takes the entry's character off the font bitmap */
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
