/* The update of the texture cache: its four steps, and texture_cache_update_inlined, which runs them in order.
   The update runs each frame and during the first retries for borrowed memory.
   Each of those retries advances the cache's frame counter again. */

#ifndef TEXTURE_CACHE_UPDATE_H
#define TEXTURE_CACHE_UPDATE_H

#include "base_definitions.h"
#include <xtl.h>

enum { k_texture_cache_bias_interval_ms = 200 };

extern dword g_texture_cache_next_bias_time; /* GetTickCount deadline in milliseconds */
extern long g_texture_cache_frame_load_count; /* level reads started since the last cache update */

/* Call each borrower with an update callback. Restart the walk if it returns its block. */
void texture_cache_update_loans(void);

/* Loads bitmaps that were requested ahead of use.
   Processes up to five requests, or none if the asynchronous task count exceeds 25.
   The count includes other kinds of work and can include finished tasks.
   Drop each request even if loading fails. */
void texture_cache_load_predicted_bitmaps(void);

/* Advance both the cache frame number and the page clock. The page clock is the tick count that tells
   how long ago a block was used. When the frame number wraps to zero,
   forget recent textures and restart at frame 4. */
void texture_cache_advance_frame(void);

/* Adjust the level bias between 0 and 2 according to page use and load failures.
   A higher bias favors smaller textures. Each unit favors one more halving of the dimensions.
   Reset the bias to zero when dynamic scaling is off or the cache has no pages. */
void texture_cache_update_scale(void);

/* Updates the blocks that are lent out, loads predicted bitmaps and counts the frame. The first update
   past the 200 millisecond deadline adjusts the level bias and sets a new deadline. */
static inline void texture_cache_update_inlined(void)
{
	texture_cache_update_loans();
	texture_cache_load_predicted_bitmaps();
	texture_cache_advance_frame();
	if (GetTickCount() > g_texture_cache_next_bias_time)
	{
		g_texture_cache_next_bias_time = GetTickCount() + k_texture_cache_bias_interval_ms;
		texture_cache_update_scale();
	}
	g_texture_cache_frame_load_count = 0;
}

#endif
