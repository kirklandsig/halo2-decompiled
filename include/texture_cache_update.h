/* TEXTURE_CACHE_UPDATE.H: the texture cache's per-frame update, the text of
   texture_cache_update_frame (xbox_texture_cache_update.cpp). Retail calls texture_cache_update_frame from its
   callers, but in havok_physical_pool_get's retry loop the text stands in place with its four
   calls. */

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

/* updates the locks and the loads, and every 200 milliseconds the scale */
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
