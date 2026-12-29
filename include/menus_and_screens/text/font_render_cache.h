/* The renderer keeps a ring of characters drawn into the font bitmap. */

#ifndef FONT_RENDER_CACHE_H
#define FONT_RENDER_CACHE_H

#include "base_definitions.h"

/* A slot in g_glyph_cache. The position gives the top left pixel of the character. */
struct s_font_render_entry
{
	long character_index; /* The character's record in g_font_glyph_records, or NONE for a free slot. */
	union
	{
		long packed_position;
		struct
		{
			short x;
			short y;
		} position;
	};
};

#include "glyph_cache.h"

#endif
