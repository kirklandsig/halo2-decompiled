/* An entry of the ring of characters that are drawn into the font bitmap (g_glyphs_storage): the character's
   index in the font character cache, or NONE, and the place of its pixels in the bitmap. */
#ifndef FONT_RENDER_CACHE_H
#define FONT_RENDER_CACHE_H

#include "base_definitions.h"

struct s_font_render_entry
{
	long character_index;
	union
	{
		long unknown04;
		struct { short x, y; } position;
	};
};

#include "glyphs_storage.h"

#endif
