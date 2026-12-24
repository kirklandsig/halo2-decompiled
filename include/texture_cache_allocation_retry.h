/* Borrows memory from the texture cache, and tries again until it succeeds or a time limit passes. Code that
   needs a large block for a while, such as the movie player and the physics library, gets it this way. */

#ifndef TEXTURE_CACHE_ALLOCATION_RETRY_H
#define TEXTURE_CACHE_ALLOCATION_RETRY_H

#include "physical_memory.h"
#include <xtl.h>
#include <d3d8.h>

extern s_physical_object *g_texture_cache_physical_memory;
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release);
void texture_cache_update_frame(void);
double timing_ticks_to_seconds(__int64 ticks);

/* Reads the processor's time stamp counter. The instruction leaves the value where a function returns it. */
static __forceinline __int64 time_stamp_counter_read(void)
{
	__asm rdtsc
}

static __forceinline __int64 timing_read_timestamp_counter(void)
{
	__int64 timestamp = 0;
	timestamp = time_stamp_counter_read();
	return timestamp;
}

/* The update of the cache between two attempts. havok_physical_pool_get has the update in place
   (texture_cache_update.h) instead of a call. */
#ifndef PHYSICAL_MEMORY_UPDATE
#define PHYSICAL_MEMORY_UPDATE texture_cache_update_frame
#endif

/* Returns the address of the block or 0. After each of the first maximum_pumps failed attempts the cache is
   updated. After that the attempts go on until timeout seconds have passed since the start, and other threads
   run in between. update and release are the callbacks for the block (texture_cache_borrow_memory). */
static __forceinline long texture_cache_borrow_with_timeout(long size, long user_data, long update, long release,
	long maximum_pumps, real timeout)
{
	__int64 start = timing_read_timestamp_counter();
	long result = 0;
	if (size > 0)
	{
		long page_count = g_texture_cache_physical_memory->page_count;
		if (page_count > 0)
		{
			long pumps = 0;
			do
			{
				result = texture_cache_borrow_memory(size, user_data, update, release);
				if (result == 0)
				{
					if (pumps < maximum_pumps)
					{
						pumps++;
						PHYSICAL_MEMORY_UPDATE();
					}
					else
					{
						__int64 elapsed = timing_read_timestamp_counter() - start;
						if (elapsed < 0)
							elapsed = 0;
						if (!((real)timing_ticks_to_seconds(elapsed) < timeout))
							break;
						D3DDevice_KickPushBuffer();
						D3DDevice_IsBusy();
						SwitchToThread();
					}
				}
			} while (result == 0);
		}
	}
	return result;
}

#endif
