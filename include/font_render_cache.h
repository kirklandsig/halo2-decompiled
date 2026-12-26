/* The renderer keeps a ring of characters drawn into the font bitmap. */

#ifndef FONT_RENDER_CACHE_H
#define FONT_RENDER_CACHE_H

#include "base_definitions.h"

/* A slot in g_glyphs_storage. The position gives the top left pixel of the character. */
struct s_font_render_entry
{
	long character_index; /* Cache index, or NONE for a free slot. */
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

#include "glyphs_storage.h"

#endif
