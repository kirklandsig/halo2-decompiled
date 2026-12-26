// @flags /O2 /Gr
/* The animation cache loads animation graph resources on demand or ahead of time. When space runs low,
   the allocator favors spans of pages whose most recently used block is older. */

#include <xtl.h>
#include "base_definitions.h"
#include "voice_memory.h"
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
	k_animation_cache_load_limit = 0x200,
	k_animation_cache_request_limit = 0x80,

	k_animation_load_limit = 8,  /* at a time */
	k_pending_task_limit = 25,  /* nothing is loaded ahead while more reads are waiting */
	k_allocation_retry_count = 3,

	k_animation_read_priority_now = 8,

	k_requests_full_interval = 30000,  /* in milliseconds */
	k_unnamed_load = 0x7000180,  /* the name that a load ahead gives; nothing uses the names */
};

const s_animation_cache_priority g_animation_cache_priorities[k_animation_priority_count] =
{
	{ k_animation_read_priority_now, 0, 0 },
	{ 5, 10, 30 },
	{ 2, 20, 50 },
};

s_page_cache_allocator *g_animation_cache_physical_memory;
dword g_animation_cache_memory;
long g_animation_cache_memory_size;
long g_animation_cache_page_count;

/* Each load uses the index of its block. */
s_record_pool *g_animation_cache_loads;
s_record_pool *g_animation_cache_requests;
/* The system time in milliseconds from which a full request array is noted again, k_requests_full_interval after the
   last time. Nothing else comes of it. */
dword g_animation_cache_request_full_time;
bool g_animation_cache_initialized;
bool g_animation_cache_active;

long g_animation_cache_update_count;

void animation_cache_process_requests(void);
long animation_cache_allocate_block(s_cache_resource *resource, long allocation_limit, bool flush);
void animation_cache_load_begin(s_animation_cache_load *load, long name, long priority);
bool animation_cache_load_wait(s_animation_cache_load *load);
void __stdcall animation_cache_block_delete(long block_index);
bool __stdcall animation_cache_block_busy(long block_index);

/* Allocates the cache's memory, less in a campaign than in the shared stage, and gives the allocator its
   pages. */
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

/* Gets the index of the request that waits for a resource, or NONE. */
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

/* Queues an advance request if space permits. A duplicate keeps its original priority. If the resource
   already has a block, the request limits its age even while the read is still in progress. */
// @retail 0x1236f0
void animation_cache_request_resource(s_cache_resource *resource, bool urgent)
{
	if (g_animation_cache_active)
	{
		long priority = (urgent ? 0 : 1) + 1; /* _animation_priority_urgent or _animation_priority_predicted */

		if (resource->block_index == NONE)
		{
			if (animation_cache_find_request(resource) == NONE)
			{
				long request_index = record_pool_allocate(g_animation_cache_requests);

				if (request_index != NONE)
				{
					s_animation_cache_request *request = &((s_animation_cache_request *)g_animation_cache_requests->data)[request_index & 0xffff];

					request->priority = priority;
					request->resource = resource;
					animation_cache_process_requests();
				}
				else if (GetTickCount() > g_animation_cache_request_full_time)
				{
					g_animation_cache_request_full_time = GetTickCount() + k_requests_full_interval;
				}
			}
		}
		else
		{
			long age = g_animation_cache_priorities[priority].age;
			long *last_used_time = &((s_physical_block *)g_animation_cache_physical_memory->blocks->data)[resource->block_index & 0xffff].time;
			long time = g_animation_cache_physical_memory->time;

			if (time - *last_used_time > age)
			{
				*last_used_time = time - age;
			}
		}
	}
}

/* Gets the data of a resource. One that is not loaded is loaded now, and the game waits until it is there. */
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

		block_index = animation_cache_allocate_block(resource, 0, true);
		load = &((s_animation_cache_load *)g_animation_cache_loads->data)[datum_new_at_index_with_salt(g_animation_cache_loads, block_index) & 0xffff];
		load->handle = NONE;
		load->done = false;
		load->resource = resource;
		resource->block_index = block_index;
		animation_cache_load_begin(load, name, _animation_priority_now);
	}
	else
	{
		animation_cache_load_wait(&((s_animation_cache_load *)g_animation_cache_loads->data)[block_index & 0xffff]);
	}
	((s_physical_block *)g_animation_cache_physical_memory->blocks->data)[resource->block_index & 0xffff].time = g_animation_cache_physical_memory->time;
	block = &((s_physical_block *)g_animation_cache_physical_memory->blocks->data)[resource->block_index & 0xffff];
	return (void *)(g_animation_cache_memory + (block->offset << g_animation_cache_physical_memory->page_shift));
}

/* Creates the arrays of loads and requests and the allocator, which has no pages until
   animation_cache_memory_initialize. */
// @retail 0x123180
void animation_cache_initialize(void)
{
	if (!g_animation_cache_initialized)
	{
		g_animation_cache_initialized = true;
		g_animation_cache_loads = data_new("xbox animation", k_animation_cache_load_limit, sizeof(s_animation_cache_load), 0, g_memory_virtual_allocator);
		g_animation_cache_requests = data_new("xbox predicted animations", k_animation_cache_request_limit, sizeof(s_animation_cache_request), 0, g_memory_virtual_allocator);
		g_animation_cache_physical_memory = physical_memory_new("xbox animation cache", 0, k_animation_cache_page_bits, k_animation_cache_load_limit,
			animation_cache_block_delete, animation_cache_block_busy, 0, g_memory_virtual_allocator);
		g_animation_cache_page_count = 0;
		g_animation_cache_memory_size = 0;
		g_animation_cache_memory = 0;
	}
}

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

/* Starts streaming, with no loads and no requests. */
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

/* Stops streaming: frees every block and marks the arrays as not valid. */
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

/* Starts a new tick of the allocator's clock, lifts its limits and starts loading what is requested. The
   state is cleared and the clock read through volatile to match the original's code. */
// @retail 0x123430
void animation_cache_update(void)
{
	if (g_animation_cache_initialized && g_animation_cache_active)
	{
		s_page_cache_allocator *physical = g_animation_cache_physical_memory;
		*(long volatile *)&physical->state = _page_cache_frees_oldest;
		long time = *(long volatile *)&physical->time;
		if (time == 0x7fffffff)
			physical_memory_reset_time(physical);
		else
			physical->time = time + 1;
		for (long i = 0; i < 8; i++)
			physical->limits[i] = 0x7fffffff;
		animation_cache_process_requests();
		g_animation_cache_update_count++;
	}
}

/* Returns a block index or NONE. If flush is set and space runs out, each of up to three retries
   advances the clock so blocks used this tick can be freed. Blocks still loading are eligible too,
   but animation_cache_block_delete waits for their reads before releasing them. */
// @retail 0x1234a0
long animation_cache_allocate_block(s_cache_resource *resource, long allocation_limit, bool flush)
{
	long block_index = physical_memory_allocator_reserve(g_animation_cache_physical_memory, resource->size, allocation_limit);

	if (block_index == NONE && flush)
	{
		long attempts;

		g_animation_cache_physical_memory->delete_proc = animation_cache_block_delete;
		g_animation_cache_physical_memory->busy_proc = NULL;
		attempts = k_allocation_retry_count;
		while (block_index == NONE && attempts > 0)
		{
			s_page_cache_allocator *physical = g_animation_cache_physical_memory;

			if (physical->time == 0x7fffffff)
			{
				physical_memory_reset_time(physical);
			}
			else
			{
				physical->time++;
			}
			for (long i = 0; i < 8; i++)
			{
				physical->limits[i] = 0x7fffffff;
			}
			block_index = physical_memory_allocator_reserve(g_animation_cache_physical_memory, resource->size, allocation_limit);
			attempts--;
		}
		g_animation_cache_physical_memory->delete_proc = animation_cache_block_delete;
		g_animation_cache_physical_memory->busy_proc = animation_cache_block_busy;
	}
	return block_index;
}

/* Gets a block and a load for a resource, or NULL when there is no room at this priority. */
// @retail 0x123550
s_animation_cache_load *animation_cache_load_new(s_cache_resource *resource, long priority)
{
	long size = resource->size;
	s_page_cache_allocator *physical = g_animation_cache_physical_memory;
	long allocation_limit = g_animation_cache_priorities[priority].allocation_limit;
	s_animation_cache_load *result = NULL;
	long block_index = physical_memory_allocator_reserve(physical, size, allocation_limit);

	if (block_index != NONE)
	{
		result = &((s_animation_cache_load *)g_animation_cache_loads->data)[datum_new_at_index_with_salt(g_animation_cache_loads, block_index) & 0xffff];
		result->done = false;
		result->handle = NONE;
		result->resource = resource;
		resource->block_index = block_index;
	}
	return result;
}

/* Starts to read a load's resource into its block, in whole sectors of 512 bytes; with priority 0 it waits
   for the end. name is not used for anything: the copies through name_pointer and read are there to match the
   original's code. */
// @retail 0x1235b0
void animation_cache_load_begin(s_animation_cache_load *load, long name, long priority)
{
	long const *const name_pointer = &name;
	s_cache_resource *resource = load->resource;
	s_physical_block *block;
	void *buffer;
	long size;

	load->done = false;
	block = &((s_physical_block *)g_animation_cache_physical_memory->blocks->data)[resource->block_index & 0xffff];
	buffer = (void *)(g_animation_cache_memory + (block->offset << g_animation_cache_physical_memory->page_shift));
	size = resource->size;
	if (size & (k_cache_file_sector_size - 1))
	{
		size = (size | (k_cache_file_sector_size - 1)) + 1;
	}
	load->done = false;
	struct
	{
		long priority;
		long tag;
	} volatile read;
	read.priority = g_animation_cache_priorities[priority].read_priority;
	dword location = resource->location;
	name = resource->unknown00;
	read.tag = *name_pointer;
	load->handle = cache_file_queue_location_read(location, size, buffer, NULL, &load->done, _async_category_animations, read.priority);
	if (priority == _animation_priority_now)
	{
		animation_cache_load_wait(load);
	}
	((s_physical_block *)g_animation_cache_physical_memory->blocks->data)[load->resource->block_index & 0xffff].time = g_animation_cache_physical_memory->time - g_animation_cache_priorities[priority].age;
}

/* Waits for a load if its read is not done yet, raising the priority of the read; true if it had to wait. */
// @retail 0x1237a0
bool animation_cache_load_wait(s_animation_cache_load *load)
{
	bool result = false;

	if (load->handle != NONE)
	{
		if (!load->done)
		{
			async_task_set_priority(load->handle, k_animation_read_priority_now);
			async_wait_until_done(&load->done, false);
			result = true;
		}
		load->handle = NONE;
	}
	return result;
}

/* Tells the allocator whether a block is still being read into. */
// @retail 0x1238b0
bool __stdcall animation_cache_block_busy(long block_index)
{
	bool result = false;
	s_animation_cache_load *load = &((s_animation_cache_load *)g_animation_cache_loads->data)[block_index & 0xffff];

	if (load->handle != NONE && !load->done)
	{
		result = true;
	}
	return result;
}

/* Called by the allocator when it frees a block: waits for the read into it and marks the resource as not
   loaded. */
// @retail 0x1238f0
void __stdcall animation_cache_block_delete(long block_index)
{
	s_animation_cache_load *load = &((s_animation_cache_load *)g_animation_cache_loads->data)[block_index & 0xffff];

	animation_cache_load_wait(load);
	load->resource->block_index = NONE;
	record_pool_release(g_animation_cache_loads, block_index);
}

// Counts the loads whose data is not there yet.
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

/* Advances to the next occupied slot and reconstructs its handle from the salt and index. */
static __forceinline byte *request_datum_iterator_next(s_data_datum_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = record_pool_get_next_used_index(data, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (*(short *)result << 16) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	iterator->datum = result;
	return result;
}

/* Skips the queue when many reads are waiting. Urgent requests get the first pass.
   Each request removed counts toward k_animation_load_limit along with unfinished loads, even if its
   resource already has a block. Requests that cannot get a block stay in the queue. */
// @retail 0x1239d0
void animation_cache_process_requests(void)
{
	s_record_pool *requests = g_animation_cache_requests;

	if (requests->valid && async_globals.tasks_added <= k_pending_task_limit)
	{
		long loads = animation_cache_count_pending_loads();
		s_record_pool_iterator iterator;
		s_data_datum_iterator next_iterator;
		s_animation_cache_request *request;

		iterator.data = requests;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		// First what is urgent
		while ((request = (s_animation_cache_request *)data_iterator_next_calling(&iterator)) != NULL && loads < k_animation_load_limit)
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
				loads++;
			}
		}

		// Then the rest
		next_iterator.data = g_animation_cache_requests;
		next_iterator.index = NONE;
		next_iterator.datum_index = NONE;
		while ((request = (s_animation_cache_request *)request_datum_iterator_next(&next_iterator)) != NULL && loads < k_animation_load_limit)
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
				record_pool_release(g_animation_cache_requests, next_iterator.datum_index);
				loads++;
			}
		}
	}
}
