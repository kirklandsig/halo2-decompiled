// @flags /O2 /Ob1 /Gr
/* The texture cache advances once per frame and also between the first attempts to borrow memory
   from it. Each such retry advances the cache's frame counter again. The two functions have a file
   of their own to match the original's code. */

#include "physical_memory.h"
#include "texture_cache_update.h"
#include "xbox_texture_cache_update.h"
#include "texture_cache_allocation_retry.h"
#include "bitmap_texture_fetch.h"
#include "texture_cache_bitmaps.h"

// Counts a frame of the texture cache and advances the page cache's clock. When the frame counter wraps
// to zero, clears the cached bitmaps' texture references and restarts the count.
// @retail 0x12c5b0
void texture_cache_advance_frame(void)
{
	if (++g_texture_cache_frame_index == 0)
	{
		texture_cache_forget_recent_textures();
	}
	physical_memory_new_frame(g_texture_cache_physical_memory);
}

/* Calls the update callbacks of borrowed blocks, loads bitmaps requested ahead of use and advances the frame.
   The steps are in texture_cache_update.h.
   The first call past the deadline adjusts the mipmap level bias and sets the next deadline
   200 milliseconds ahead. A higher bias favors smaller versions of textures when dynamic scaling
   is enabled. Every call clears the count of level reads started since the last update. */
// @retail 0x12c600
void texture_cache_update_frame(void)
{
	texture_cache_update_inlined();
}
