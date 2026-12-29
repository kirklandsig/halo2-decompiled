/* A cached character has a header, a separate block of compressed pixels and, once drawn,
   a slot in the font bitmap. */

#ifndef FONT_CACHE_CHARACTERS_H
#define FONT_CACHE_CHARACTERS_H

#include "base_definitions.h"
#include "data_array.h"
#include "font_render_cache.h"

/* The slot number in a character's datum index (data_array.h). */
enum { k_font_character_index_mask = k_record_pool_index_mask };

/* The ready state covers the header only. A separate read loads the pixels. */
enum
{
	_font_character_state_none,
	_font_character_state_reading_header_offset,
	_font_character_state_header_offset_ready,
	_font_character_state_reading_header,
	_font_character_state_ready,
};

/* The header of a character in the font cache file. The loader clamps width and height to
   0 through 128 pixels and the compressed size to 1 through 4096 bytes. */
struct s_font_character_header
{
	word advance_width; /* Signed pixel advance added to bearing_x and kerning by text layout. */
	word pixels_size; /* Compressed bytes. */
	short width;
	short height;
	/* From the pen to the left edge of the picture, and from the baseline up to its top edge, in pixels. */
	short bearing_x;
	short bearing_y;
	dword pixels_offset; /* Byte offset in the font file. */
};

/* The lookup table keys characters by file. Two font slots can share the same file. */
struct s_font_character_key
{
	long file_index;
	long character;
};

/* One record in g_font_glyph_records. Each ready flag marks completion of its asynchronous read. */
struct s_font_character
{
	short salt;
	word unused_after_salt; /* The cache clears this word but never reads it. */
	s_font_character_key key;
	bool volatile header_offset_ready;
	bool volatile header_ready;
	byte unknown0e[2];
	long state;
	long task;
	long header_offset; /* In 16-byte units from 0x40400, initially NONE. */
	s_font_character_header header;
	/* Datum index of the pixel record and of its block in the pixel buffer (font_character_loading.cpp).
	   NONE before allocation and again after the block is evicted. */
	long pixels_index;
	long last_used_frame; /* Frame of the last request through font_cache_get_character, even if the header was still loading. */
	long render_index; /* NONE when absent from the bitmap. */
};

extern s_record_pool *g_font_glyph_records;

static inline s_font_render_entry *font_render_entry_get(long render_index)
{
	return &g_glyph_cache.entries[render_index];
}

/* Returns the cached character at an allocated character index.
   The low half selects its slot without checking the salt. */
static inline s_font_character *font_character_at_index(long character_index)
{
	return (s_font_character *)(g_font_glyph_records->data +
		(character_index & k_font_character_index_mask) * sizeof(s_font_character));
}

/* Returns the character's header once it has been checked, or NULL until then.
   Requires an allocated character index. The pixels need not be ready. */
static inline s_font_character_header *font_cache_character_get_header(long character_index)
{
	s_font_character_header *header = NULL;
	s_font_character *character = font_character_at_index(character_index);

	if (character->state == _font_character_state_ready)
		header = &character->header;
	return header;
}

/* Returns the character's slot in the font bitmap, or NONE if the character index is NONE
   or the character has no slot. */
static inline long font_cache_character_render_index_get(long character_index)
{
	long render_index = NONE;

	if (character_index != NONE)
		render_index = font_character_at_index(character_index)->render_index;
	return render_index;
}

/* Unlinks a slot of the font bitmap (render_index) and its character in both directions.
   Ignores NONE. */
static inline void font_render_entry_clear(long render_index)
{
	if (render_index != NONE)
	{
		long character_index = font_render_entry_get(render_index)->character_index;

		if (character_index != NONE)
			font_character_at_index(character_index)->render_index = NONE;
		font_render_entry_get(render_index)->character_index = NONE;
	}
}

#endif
