/* The texture cache's update for each frame, as an inline function. Most code calls
   texture_cache_update_frame (src/xbox_texture_cache_update.cpp), but havok_physical_pool_get has the update
   in place. */

#ifndef TEXTURE_CACHE_UPDATE_H
#define TEXTURE_CACHE_UPDATE_H

#include "base_definitions.h"
#include <xtl.h>

extern dword g_texture_cache_next_bias_time;
extern long g_texture_cache_frame_load_count;

void texture_cache_update_locks(void);
void texture_cache_load_predicted_bitmaps(void);
void texture_cache_advance_frame(void);
void texture_cache_update_scale(void);

/* Updates the blocks that are lent out, loads predicted bitmaps and counts the frame. The first update
   past the 200 millisecond deadline adjusts the level bias and sets a new deadline. */
static inline void texture_cache_update_inlined(void)
{
	texture_cache_update_locks();
	texture_cache_load_predicted_bitmaps();
	texture_cache_advance_frame();
	if (GetTickCount() > g_texture_cache_next_bias_time)
	{
		g_texture_cache_next_bias_time = GetTickCount() + 200;
		texture_cache_update_scale();
	}
	g_texture_cache_frame_load_count = 0;
}

#endif
