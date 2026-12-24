// @flags /O2 /Ob1 /Gr
/* the texture cache's per-frame update (texture_cache_bitmaps.cpp's state).
   Retail calls both functions out of line, so they live in a file of their own
   built /Ob1, where LTCG doesn't inline them: texture_cache_update_frame from its callers (bink
   playback, havok memory, the simulation world's buffers), and texture_cache_advance_frame from
   the update's text, also where that stands in havok_physical_pool_get's loop. */

#include "base_definitions.h"
#include "physical_memory.h"
#include "texture_cache_update.h"

extern s_physical_object *g_texture_cache_physical_memory;
extern long g_texture_cache_frame_index;

void texture_cache_forget_recent_textures(void);

// Counts a frame of the texture cache and moves the clock of its memory on.
// @retail 0x12c5b0
void texture_cache_advance_frame(void)
{
	if (++g_texture_cache_frame_index == 0)
	{
		texture_cache_forget_recent_textures();
	}
	physical_memory_new_frame(g_texture_cache_physical_memory);
}

/* updates the locks and the loads, and every 200 milliseconds the scale */
// @retail 0x12c600
void texture_cache_update_frame(void)
{
	texture_cache_update_inlined();
}
