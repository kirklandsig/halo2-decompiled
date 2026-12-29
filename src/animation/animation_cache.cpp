// @flags /O2 /Gr
/* The animation cache loads animation graph resources on demand or ahead of time. A resource is a
   stretch of clip data in a cache file. A clip names its resource and a byte offset inside it. Start at
   animation_cache_get_resource for a clip needed now or animation_cache_request_resource for an advance read.
   A block holds one resource in consecutive 2 KB pages. When space runs low, the allocator favors
   spans of pages whose most recently used block is older. While the cache is active,
   animation_cache_update advances its clock and retries queued requests each game tick.
   animation_cache_memory_initialize gives the cache its memory, whose size depends on the stage of the game. */

#include <xtl.h>
#include "base_definitions.h"
#include "layout_checks.h"
#include "physical_memory_stages.h"
#include "data_array.h"
#include "data_slot_walk.h"
#include "animation_cache.h"
#include "physical_memory.h"
#include "globals.h"
#include "async.h"
#include "cache_file_reads.h"
#include "record_pool.h"
#include "game_memory_stage_callbacks.h"

enum
{
	k_animation_cache_page_bits = 11,
	k_animation_cache_page_size = 1 << k_animation_cache_page_bits,
	k_shared_animation_cache_size = 0x400000,
	k_campaign_animation_cache_size = 0x300000,
	k_animation_cache_block_capacity = 0x200,  /* one load record per block */
	k_animation_cache_request_limit = 0x80,
	k_animation_record_alignment_bits = 0,  /* one-byte alignment */

	/* The next two limit animation_cache_process_requests, which makes two passes over the request queue. */
	k_animation_load_limit = 8,  /* unfinished loads plus requests removed across both passes */
	k_async_tasks_added_limit = 25,  /* skip both passes above this count on entry */
	k_allocation_retry_count = 3,

	k_animation_read_priority_now = 8,
	k_animation_read_priority_urgent = 5,
	k_animation_read_priority_predicted = 2,

	k_animation_protect_current_tick = 0,
	k_animation_immediate_age = 0,
	k_animation_urgent_age = 10,
	k_animation_predicted_age = 20,
	k_animation_urgent_protected_ticks = 30,
	k_animation_predicted_protected_ticks = 50,

	k_requests_full_interval_ms = 30000,
	k_unnamed_load = 0x7000180  /* placeholder name for an advance read */
};

// Each row gives the read priority, the initial age of the block and the age through
// which existing blocks are protected from eviction.
const s_animation_cache_priority g_animation_cache_priorities[k_animation_priority_count] =
{
	{ k_animation_read_priority_now, k_animation_immediate_age, k_animation_protect_current_tick },
	{ k_animation_read_priority_urgent, k_animation_urgent_age, k_animation_urgent_protected_ticks },
	{ k_animation_read_priority_predicted, k_animation_predicted_age, k_animation_predicted_protected_ticks },
};

// The allocator that divides the cache's memory into pages and blocks. It holds none of the animation data.
s_page_cache_allocator *g_animation_cache_physical_memory;
// The memory itself: its start address, its size in bytes and its number of pages.
// animation_cache_memory_initialize sets all three.
dword g_animation_cache_memory;
long g_animation_cache_memory_size;
long g_animation_cache_page_count;

// A load and the block it fills share a pool handle. The low half selects the slot and the high
// half (the salt) distinguishes successive uses. The load's handle field holds the separate
// handle of the asynchronous file read.
s_record_pool *g_animation_cache_loads;
s_record_pool *g_animation_cache_requests;
/* A failed request allocation after this deadline moves it 30 seconds past the current
   system time in milliseconds. Nothing else happens. */
dword g_animation_cache_request_full_time;
bool g_animation_cache_initialized;
bool g_animation_cache_active;

/* Counts the updates of the active cache. Nothing reads it. */
long g_animation_cache_update_count;

#define ANIMATION_CACHE_BLOCK(index) \
	(((s_physical_block *)g_animation_cache_physical_memory->blocks->data)[(index) & k_record_pool_index_mask])
#define ANIMATION_CACHE_LOAD(index) \
	(((s_animation_cache_load *)g_animation_cache_loads->data)[(index) & k_record_pool_index_mask])

void animation_cache_process_requests(void);
long animation_cache_allocate_block(s_cache_resource *resource, long minimum_age, bool retry_with_busy_blocks);
void animation_cache_load_begin(s_animation_cache_load *load, long name, long priority);
bool animation_cache_load_wait(s_animation_cache_load *load);
void __stdcall animation_cache_block_delete(long block_index);
bool __stdcall animation_cache_block_busy(long block_index);

/* Allocates cache memory, less in campaign stages than in the shared stage.
   Does nothing before animation_cache_initialize creates the allocator.
   Sets the allocator's page count even if allocation fails. */
// @retail 0x123230
void __stdcall animation_cache_memory_initialize(long stage)
{
	long size;

	if (g_animation_cache_physical_memory)
	{
		if (stage > _game_memory_stage_shared)
		{
			size = k_campaign_animation_cache_size;
			g_animation_cache_page_count = k_campaign_animation_cache_size / k_animation_cache_page_size;
		}
		else
		{
			size = k_shared_animation_cache_size;
			g_animation_cache_page_count = k_shared_animation_cache_size / k_animation_cache_page_size;
		}

		g_animation_cache_memory_size = size;
		g_animation_cache_memory = (dword)physical_memory_malloc_fixed(size, PAGE_READWRITE);
		g_animation_cache_physical_memory->set_page_count(g_animation_cache_page_count);
	}
}

/* Takes the pages back from the allocator, which frees every block. The memory itself is not freed here. */
// @retail 0x1232e0
void animation_cache_memory_dispose(void)
{
	g_animation_cache_page_count = 0;
	g_animation_cache_memory_size = 0;
	if (g_animation_cache_physical_memory)
	{
		g_animation_cache_physical_memory->set_page_count(0);
		g_animation_cache_memory = 0;
	}
}

// Returns the handle of the queued request for a resource, or NONE if there is no request.
// Once the resource has a block, the search skips the request queue and returns NONE.
// @retail 0x123680
long animation_cache_find_request(s_cache_resource *resource)
{
	long result = NONE;
	if (resource->block_index == NONE)
	{
		struct
		{
			s_animation_cache_request *request;
			s_record_pool_iterator iterator;
		} search;
		search.iterator.data = g_animation_cache_requests;
		search.iterator.index = NONE;
		search.iterator.datum_index = NONE;
		while ((search.request = (s_animation_cache_request *)slot_walk_advance(&search.iterator)) != NULL)
		{
			if (resource == search.request->resource)
			{
				result = search.iterator.datum_index;
				break;
			}
		}
	}
	return result;
}

/* Queues an advance read if the cache is active and the request pool has room. Each new entry
   triggers processing immediately, so its read can start before this call returns. A duplicate
   keeps its original priority. If the resource already has a block, even one still being read,
   the call queues nothing. It only moves an older last use forward, to 10 ticks ago for an urgent
   request or 20 ticks ago for a predicted one. */
// @retail 0x1236f0
void animation_cache_request_resource(s_cache_resource *resource, bool urgent)
{
	if (g_animation_cache_active)
	{
		// Predicted reads follow urgent reads in the table but have lower priority.
		long priority = (urgent ? 0 : 1) + (long)_animation_priority_urgent;

		if (resource->block_index == NONE)
		{
			if (animation_cache_find_request(resource) == NONE)
			{
				long request_index = record_pool_allocate(g_animation_cache_requests);

				if (request_index != NONE)
				{
					s_animation_cache_request *request =
						&((s_animation_cache_request *)g_animation_cache_requests->data)[request_index & k_record_pool_index_mask];

					request->priority = priority;
					request->resource = resource;
					animation_cache_process_requests();
				}
				else if (GetTickCount() > g_animation_cache_request_full_time)
				{
					g_animation_cache_request_full_time = GetTickCount() + k_requests_full_interval_ms;
				}
			}
		}
		else
		{
			long age = g_animation_cache_priorities[priority].age;
			long *last_used_time = &ANIMATION_CACHE_BLOCK(resource->block_index).time;
			long time = g_animation_cache_physical_memory->time;

			if (time - *last_used_time > age)
			{
				*last_used_time = time - age;
			}
		}
	}
}

// Returns the resource's data, starting the read if necessary and waiting for it to finish.
// Removes any queued request if the resource has no block yet. A short read still returns the block.
// @retail 0x1237e0
void *animation_cache_get_resource(s_cache_resource *resource, long name)
{
	long request_index = animation_cache_find_request(resource);
	long block_index;
	s_physical_block *block;

	if (request_index != NONE)
	{
		record_pool_release(g_animation_cache_requests, request_index);
	}
	block_index = resource->block_index;
	if (block_index == NONE)
	{
		s_animation_cache_load *load;

		// An immediate read assumes that allocation succeeds, if necessary after retries.
		block_index = animation_cache_allocate_block(resource, k_animation_protect_current_tick, true);
		load = &ANIMATION_CACHE_LOAD(datum_new_at_index_with_salt(g_animation_cache_loads, block_index));
		load->handle = NONE;
		load->done = false;
		load->resource = resource;
		resource->block_index = block_index;
		animation_cache_load_begin(load, name, _animation_priority_now);
	}
	else
	{
		animation_cache_load_wait(&ANIMATION_CACHE_LOAD(block_index));
	}
	ANIMATION_CACHE_BLOCK(resource->block_index).time = g_animation_cache_physical_memory->time;
	block = &ANIMATION_CACHE_BLOCK(resource->block_index);
	return (void *)(g_animation_cache_memory + (block->offset << g_animation_cache_physical_memory->page_shift));
}

/* Creates the load and request pools and the allocator, initially without pages.
   Repeated calls do nothing until disposal.
   Marks the cache initialized before allocating either pool and ignores allocation failure. */
// @retail 0x123180
void animation_cache_initialize(void)
{
	if (!g_animation_cache_initialized)
	{
		g_animation_cache_initialized = true;
		g_animation_cache_loads = data_new("xbox animation", k_animation_cache_block_capacity,
			sizeof(s_animation_cache_load), k_animation_record_alignment_bits, g_memory_virtual_allocator);
		g_animation_cache_requests = data_new("xbox predicted animations", k_animation_cache_request_limit,
			sizeof(s_animation_cache_request), k_animation_record_alignment_bits, g_memory_virtual_allocator);
		g_animation_cache_physical_memory = physical_memory_new("xbox animation cache", 0, k_animation_cache_page_bits,
			k_animation_cache_block_capacity, animation_cache_block_delete, animation_cache_block_busy,
			NULL, g_memory_virtual_allocator);
		g_animation_cache_page_count = 0;
		g_animation_cache_memory_size = 0;
		g_animation_cache_memory = 0;
	}
}

// Releases the load and request records and the cache allocator.
// @retail 0x123310
void animation_cache_dispose(void)
{
	if (g_animation_cache_initialized)
	{
		if (g_animation_cache_loads)
		{
			data_dispose(g_animation_cache_loads);
			g_animation_cache_loads = NULL;
		}
		if (g_animation_cache_requests)
		{
			data_dispose(g_animation_cache_requests);
			g_animation_cache_requests = NULL;
		}
		if (g_animation_cache_physical_memory)
		{
			g_animation_cache_physical_memory->allocator->deallocate(g_animation_cache_physical_memory);
			g_animation_cache_physical_memory = NULL;
		}
	}
	g_animation_cache_initialized = false;
}

/* Starts streaming with empty pools if the cache is initialized and inactive. */
// @retail 0x1233a0
void animation_cache_activate(void)
{
	if (g_animation_cache_initialized && !g_animation_cache_active)
	{
		g_animation_cache_active = true;
		if (g_animation_cache_loads)
		{
			g_animation_cache_loads->valid = true;
			record_pool_release_all(g_animation_cache_loads);
		}
		if (g_animation_cache_requests)
		{
			g_animation_cache_requests->valid = true;
			record_pool_release_all(g_animation_cache_requests);
		}
	}
}

// Stops streaming if the cache is initialized and active, flushing the blocks and invalidating both pools.
// Deactivation leaves queued requests in the pool. The next activation clears any that remain.
// @retail 0x1233f0
void animation_cache_deactivate(void)
{
	if (g_animation_cache_initialized && g_animation_cache_active)
	{
		physical_memory_flush(g_animation_cache_physical_memory);
		if (g_animation_cache_loads)
		{
			g_animation_cache_loads->valid = false;
		}
		if (g_animation_cache_requests)
		{
			g_animation_cache_requests->valid = false;
		}
		g_animation_cache_active = false;
	}
}

// Advances the active cache's clock, clears the allocator's eight page limits and retries queued requests.
// A page limit is the smallest page count that failed this tick for one minimum age, from 0 to 7 ticks.
// The allocator refuses requests at least that large until the limit is cleared.
// Advance reads protect blocks for 30 or 50 ticks. Both values select the blocks pointer just past
// the array as their page limit, so clearing the array has no effect on those reads.
// An immediate read passes a minimum age of zero, which bypasses the limits.
// @retail 0x123430
void animation_cache_update(void)
{
	if (g_animation_cache_initialized && g_animation_cache_active)
	{
		s_page_cache_allocator *physical = g_animation_cache_physical_memory;
		// Restore the oldest-span eviction policy before advancing the clock. The choice is cleared and the clock read
		// through volatile to match the original's code.
		*(long volatile *)&physical->choice = _page_cache_frees_oldest;
		long time = *(long volatile *)&physical->time;
		if (time == k_page_cache_maximum_time)
			physical_memory_reset_time(physical);
		else
			physical->time = time + 1;
		for (long age = 0; age < (long)NUMBEROF(physical->limits); age++)
			physical->limits[age] = k_page_cache_unbounded_limit;
		animation_cache_process_requests();
		g_animation_cache_update_count++;
	}
}

/* Reserves a block and returns its handle or NONE. Blocks at most minimum_age ticks old stay
   in place. With retry_with_busy_blocks set, up to three retries advance the clock and skip the
   busy check. An immediate read passes a zero age limit, so the next tick makes blocks used this
   tick eligible. Eviction waits for unfinished reads.
   Backdating can put a block's last use below tick zero. The allocator compares last use plus age
   limit with the clock as unsigned values. A block whose sum is negative therefore looks recent
   and stays in place, even on a retry. */
// @retail 0x1234a0
long animation_cache_allocate_block(s_cache_resource *resource, long minimum_age, bool retry_with_busy_blocks)
{
	long block_index = physical_memory_allocator_reserve(g_animation_cache_physical_memory, resource->size, minimum_age);

	if (block_index == NONE && retry_with_busy_blocks)
	{
		long attempts;

		g_animation_cache_physical_memory->delete_proc = animation_cache_block_delete;
		g_animation_cache_physical_memory->busy_proc = NULL;
		attempts = k_allocation_retry_count;
		while (block_index == NONE && attempts > 0)
		{
			s_page_cache_allocator *physical = g_animation_cache_physical_memory;

			// Age the blocks and forget failed allocation sizes before trying again.
			if (physical->time == k_page_cache_maximum_time)
			{
				physical_memory_reset_time(physical);
			}
			else
			{
				physical->time++;
			}
			for (long age = 0; age < (long)NUMBEROF(physical->limits); age++)
			{
				physical->limits[age] = k_page_cache_unbounded_limit;
			}
			block_index = physical_memory_allocator_reserve(g_animation_cache_physical_memory, resource->size, minimum_age);
			attempts--;
		}
		g_animation_cache_physical_memory->delete_proc = animation_cache_block_delete;
		g_animation_cache_physical_memory->busy_proc = animation_cache_block_busy;
	}
	return block_index;
}

/* Reserves a block and returns its load record, or NULL if allocation fails.
   The allocator's limits array holds the smallest page count that failed this tick for each
   minimum age. The allocator clamps both advance reads' minimum ages (30 and 50 ticks) to index 8,
   one past the end of that array. It reads the adjacent blocks pointer as a page limit and
   rejects requests at or above that limit before looking for space. */
// @retail 0x123550
s_animation_cache_load *animation_cache_load_new(s_cache_resource *resource, long priority)
{
	long size = resource->size;
	s_page_cache_allocator *physical = g_animation_cache_physical_memory;
	long minimum_age = g_animation_cache_priorities[priority].minimum_age;
	s_animation_cache_load *result = NULL;
	long block_index = physical_memory_allocator_reserve(physical, size, minimum_age);

	if (block_index != NONE)
	{
		result = &ANIMATION_CACHE_LOAD(datum_new_at_index_with_salt(g_animation_cache_loads, block_index));
		result->done = false;
		result->handle = NONE;
		result->resource = resource;
		resource->block_index = block_index;
	}
	return result;
}

// Queues a read into the cache block, rounding up to whole sectors.
// Any request can wait for a task node. Only immediate reads wait here for completion.
// @retail 0x1235b0
void animation_cache_load_begin(s_animation_cache_load *load, long name, long priority)
{
	// The copies through name_pointer and read are there to match the original's code.
	long const *const name_pointer = &name;
	s_cache_resource *resource = load->resource;
	s_physical_block *block;
	void *buffer;
	long size;

	load->done = false;
	block = &ANIMATION_CACHE_BLOCK(resource->block_index);
	buffer = (void *)(g_animation_cache_memory + (block->offset << g_animation_cache_physical_memory->page_shift));
	size = resource->size;
	if (size & (k_cache_file_sector_size - 1))
	{
		size = (size | (k_cache_file_sector_size - 1)) + 1;
	}
	// The original clears done again even though no read has started yet.
	load->done = false;
	struct
	{
		long priority;
		long tag;
	} volatile read;
	read.priority = g_animation_cache_priorities[priority].read_priority;
	dword location = resource->location;
	// The resource overwrites the caller's name. The queue never receives either value.
	name = resource->read_tag;
	read.tag = *name_pointer;
	load->handle = cache_file_queue_location_read(location, size, buffer, NULL, &load->done,
		_async_category_animations, read.priority);
	if (priority == _animation_priority_now)
	{
		animation_cache_load_wait(load);
	}
	// Backdate advance reads by their priority's age. An immediate read starts at the current cache tick.
	ANIMATION_CACHE_BLOCK(load->resource->block_index).time =
		g_animation_cache_physical_memory->time - g_animation_cache_priorities[priority].age;
}

// Waits for a load's read to finish, after requesting immediate priority for it. Returns true if the
// read was unfinished. Returns false at once if the load has no read handle or the read has finished.
// Clears the handle even if the read has finished.
// @retail 0x1237a0
bool animation_cache_load_wait(s_animation_cache_load *load)
{
	bool result = false;

	if (load->handle != NONE)
	{
		if (!load->done)
		{
			// The task can already have this priority or leave the queue before the call.
			// The wait depends only on the completion flag.
			async_task_set_priority(load->handle, k_animation_read_priority_now);
			async_wait_until_done(&load->done, false);
			result = true;
		}
		load->handle = NONE;
	}
	return result;
}

// Tells the allocator a block is busy only while its load has a read handle and done is clear.
// @retail 0x1238b0
bool __stdcall animation_cache_block_busy(long block_index)
{
	bool result = false;
	s_animation_cache_load *load = &ANIMATION_CACHE_LOAD(block_index);

	if (load->handle != NONE && !load->done)
	{
		result = true;
	}
	return result;
}

// Releases the load record and marks the resource as unloaded when the allocator frees its block.
// Waits for the read to finish before the allocator reuses the pages.
// @retail 0x1238f0
void __stdcall animation_cache_block_delete(long block_index)
{
	s_animation_cache_load *load = &ANIMATION_CACHE_LOAD(block_index);

	animation_cache_load_wait(load);
	load->resource->block_index = NONE;
	record_pool_release(g_animation_cache_loads, block_index);
}

// Counts unfinished loads, including those without read handles.
// @retail 0x123970
long animation_cache_count_pending_loads(void)
{
	long count = 0;
	s_record_pool_iterator iterator;
	s_animation_cache_load *load;

	iterator.data = g_animation_cache_loads;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((load = (s_animation_cache_load *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (!load->done)
		{
			count++;
		}
	}
	return count;
}

// Advance to the next occupied slot and return its request, or NULL at the end.
// The shared data_datum_iterator_next_called returns a boolean.
static __forceinline byte *request_datum_iterator_next(s_data_datum_iterator *iterator)
{
	s_record_pool *requests = iterator->data;
	long index = record_pool_get_next_used_index(requests, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = requests->data + requests->size * index;
		iterator->index = index;
		// The request salt is read as a short from the slot's byte address to match the original's code.
		// A typed request changes the load order.
		iterator->datum_index =
			(*(short *)(result + (long)offsetof(s_animation_cache_request, salt)) << k_record_pool_salt_shift) | index;
	}
	else
	{
		iterator->index = requests->maximum_count;
		iterator->datum_index = NONE;
		result = NULL;
	}
	iterator->datum = result;
	return result;
}

/* Starts queued animation reads in two passes over the request queue. The first pass takes only
   urgent requests. The second takes any request still queued.
   Both passes require a valid request pool and async_globals.tasks_added at most 25 on entry.
   That counter holds every task still on the work list at the last recount, even one already
   marked done, plus every submission since. Neither pass rechecks it.
   Unfinished loads at entry and each request removed share a limit of eight across both passes.
   A completion during either pass makes no room for another request here. Requests stay queued
   while the cache is inactive or no block is available. */
// @retail 0x1239d0
void animation_cache_process_requests(void)
{
	s_record_pool *requests = g_animation_cache_requests;

	if (requests->valid && async_globals.tasks_added <= k_async_tasks_added_limit)
	{
		long loads_used = animation_cache_count_pending_loads();
		s_record_pool_iterator iterator;
		s_data_datum_iterator remaining_requests;
		s_animation_cache_request *request;

		// Give urgent requests first use of the remaining load slots.
		iterator.data = requests;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((request = (s_animation_cache_request *)data_iterator_next_calling(&iterator)) != NULL &&
			loads_used < k_animation_load_limit)
		{
			if (request->priority == _animation_priority_urgent)
			{
				s_cache_resource *resource = request->resource;

				if (!g_animation_cache_active)
				{
					continue;
				}
				if (resource->block_index == NONE)
				{
					s_animation_cache_load *load = animation_cache_load_new(resource, _animation_priority_urgent);

					if (!load)
					{
						continue;
					}
					animation_cache_load_begin(load, k_unnamed_load, _animation_priority_urgent);
				}
				record_pool_release(g_animation_cache_requests, iterator.datum_index);
				loads_used++;
			}
		}

		// Try remaining requests up to the load limit, including urgent ones that could not get a block.
		remaining_requests.data = g_animation_cache_requests;
		remaining_requests.index = NONE;
		remaining_requests.datum_index = NONE;
		while ((request = (s_animation_cache_request *)request_datum_iterator_next(&remaining_requests)) != NULL &&
			loads_used < k_animation_load_limit)
		{
			long priority = request->priority;
			s_cache_resource *resource = request->resource;

			if (g_animation_cache_active)
			{
				if (resource->block_index == NONE)
				{
					s_animation_cache_load *load = animation_cache_load_new(resource, priority);

					if (!load)
					{
						continue;
					}
					animation_cache_load_begin(load, k_unnamed_load, priority);
				}
				record_pool_release(g_animation_cache_requests, remaining_requests.datum_index);
				loads_used++;
			}
		}
	}
}
