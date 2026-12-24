/* TEXTURE_CACHE_ALLOCATION_RETRY.H: texture_cache_borrow_memory retried until it succeeds or a time
   limit passes, as pending_message_request_allocate, simulation_view_start_sending_state and
   message_of_the_day_received expand it inline */

#ifndef TEXTURE_CACHE_ALLOCATION_RETRY_H
#define TEXTURE_CACHE_ALLOCATION_RETRY_H

#include "physical_memory.h"
#include <xtl.h>
#include <d3d8.h>

extern s_physical_object *g_texture_cache_physical_memory;
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release);
void texture_cache_update_frame(void);
double timing_ticks_to_seconds(__int64 ticks);

/* the time stamp counter */
/* the counter's raw value, left in EDX:EAX */
static __forceinline __int64 time_stamp_counter_read(void)
{
	__asm rdtsc
}

static __forceinline __int64 timing_read_timestamp_counter(void)
{
	__int64 local_0 = 0;
	local_0 = time_stamp_counter_read();
	return local_0;
}

/* the step between two attempts: retail calls texture_cache_update_frame from every retry loop
   but havok_physical_pool_get's, where its text stands in place (texture_cache_update.h) */
#ifndef PHYSICAL_MEMORY_UPDATE
#define PHYSICAL_MEMORY_UPDATE texture_cache_update_frame
#endif

/* at most maximum_pumps calls of texture_cache_update_frame between the attempts, then
   until timeout seconds have passed since the first */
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
