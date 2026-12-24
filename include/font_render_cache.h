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
