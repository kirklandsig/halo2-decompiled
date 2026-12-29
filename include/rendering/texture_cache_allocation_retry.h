/* Borrows memory from the texture cache and tries again for a limited time if the loan fails.
   Start at texture_cache_borrow_with_timeout. Movies, physics, saved games and network transfers use it.
   A failed loan gives the cache a chance to free pages before the borrower yields to other threads.
   The file also reads the processor's time stamp counter, which measures the time spent. */

#ifndef TEXTURE_CACHE_ALLOCATION_RETRY_H
#define TEXTURE_CACHE_ALLOCATION_RETRY_H

#include "physical_memory.h"
#include <xtl.h>
#include <d3d8.h>
#include "texture_cache_bitmaps.h"
#include "xbox_texture_cache_update.h"
#include "timing_counters.h"

/* The long wait allows this many cache updates before the first deadline check.
   See texture_cache_bitmaps.h for the short wait. */
enum { k_texture_cache_borrow_maximum_updates = 90 };
#define k_texture_cache_borrow_timeout_seconds 1.0f

/* What advances the cache between two attempts. A file can define it before it includes this header:
   physlib_memory_pools.cpp has the update in place (texture_cache_update.h) instead of a call. */
#ifndef TEXTURE_CACHE_RETRY_UPDATE
#define TEXTURE_CACHE_RETRY_UPDATE texture_cache_update_frame
#endif

/* The page allocator that holds both bitmap levels and loans. */
extern s_page_cache_allocator *g_texture_cache_physical_memory;

/* Reads the processor's time stamp counter. The instruction leaves the ticks in the return registers. */
static __forceinline __int64 time_stamp_counter_read(void)
{
	__asm rdtsc
}

/* Takes a reading in ticks for timing_ticks_to_seconds. */
static __forceinline __int64 timing_read_timestamp_counter(void)
{
	__int64 timestamp = 0;
	timestamp = time_stamp_counter_read();
	return timestamp;
}

/* Borrows size bytes from the texture cache, with a time limit. Returns a 4 KB aligned address, or zero on failure,
   for a size that is not positive or if the cache has no pages.
   The cache passes the address and user_data to the update and release callbacks. A borrower with
   no release callback must return its block before the cache is emptied.

   Each of the first maximum_updates failures advances the cache and retries unconditionally.
   Later failures yield and retry only while time remains. The timeout includes the cache updates. */
static __forceinline long texture_cache_borrow_with_timeout(long size, long user_data, long update, long release,
	long maximum_updates, real timeout_seconds)
{
	__int64 start = timing_read_timestamp_counter();
	long result = 0;
	if (size > 0)
	{
		long page_count = g_texture_cache_physical_memory->page_count;
		if (page_count > 0)
		{
			long cache_updates = 0;
			do
			{
				result = texture_cache_borrow_memory(size, user_data, update, release);
				if (result == 0)
				{
					if (cache_updates < maximum_updates)
					{
						cache_updates++;
						TEXTURE_CACHE_RETRY_UPDATE();
					}
					else
					{
						__int64 elapsed = timing_read_timestamp_counter() - start;
						if (elapsed < 0)
							elapsed = 0;
						if (!((real)timing_ticks_to_seconds(elapsed) < timeout_seconds))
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
