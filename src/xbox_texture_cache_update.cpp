// @flags /O2 /Ob1 /Gr
/* The texture cache's update for each frame. Code that waits for memory from the cache also calls it between
   two attempts. The two functions have a file of their own to match the original's code. */

#include "base_definitions.h"
#include "physical_memory.h"
#include "texture_cache_update.h"
#include "xbox_texture_cache_update.h"
#include "texture_cache_allocation_retry.h"
#include "bitmap_texture_fetch.h"
#include "texture_cache_bitmaps.h"

// Counts a frame of the texture cache and moves the clock of its memory on. When the count wraps around to 0,
// the cache forgets which textures were used recently.
// @retail 0x12c5b0
void texture_cache_advance_frame(void)
{
	if (++g_texture_cache_frame_index == 0)
	{
		texture_cache_forget_recent_textures();
	}
	physical_memory_new_frame(g_texture_cache_physical_memory);
}

/* Updates the locks, loads the predicted bitmaps and counts the frame. It updates the scale when the clock
   passes the deadline set 200 milliseconds after the previous update. It then clears the frame load count. */
// @retail 0x12c600
void texture_cache_update_frame(void)
{
	texture_cache_update_inlined();
}
