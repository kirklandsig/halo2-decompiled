/* The movie player and physics pool borrow large blocks from the texture cache. Failed requests first
   update the cache a fixed number of times, then check the time limit between attempts. */

#ifndef TEXTURE_CACHE_ALLOCATION_RETRY_H
#define TEXTURE_CACHE_ALLOCATION_RETRY_H

#include "physical_memory.h"
#include <xtl.h>
#include <d3d8.h>
#include "texture_cache_bitmaps.h"
#include "xbox_texture_cache_update.h"
#include "timing_counters_and_fixups.h"

/* How most borrowers try: so many updates of the cache first, then attempts until the time is over. */
enum { k_texture_cache_borrow_attempts = 90 };
#define k_texture_cache_borrow_timeout_seconds 1.0f

extern s_page_cache_allocator *g_texture_cache_physical_memory;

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
   updated. Further retries yield to other threads until timeout seconds have elapsed since the start.
   update and release are the block callbacks passed to texture_cache_borrow_memory. */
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
