// @flags /O2 /Gr
/* ANIMATION_CACHE.CPP: the xbox animation cache, which streams the animation
   graphs' resources into blocks of a physical memory allocator
   (0x123180..0x123b00). */

#include <xtl.h>
#include "base_definitions.h"
#include "voice_memory.h"
#include "data_array.h"
#include "data_slot_walk.h"
#include "animation_cache.h"
#include "physical_memory.h"
#include "globals.h"
#include "async.h"

const s_animation_cache_priority g_animation_cache_priorities[3] =
{
	{ 8, 0, 0 },
	{ 5, 10, 30 },
	{ 2, 20, 50 },
};

/* the cache's physical memory ("xbox animation cache") */
s_physical_object *g_animation_cache_physical_memory;
dword g_animation_cache_memory;
long g_animation_cache_memory_size;
long g_animation_cache_page_count;

/* the loads, one per block of the memory ("xbox animation") */
s_record_pool *g_animation_cache_loads;
/* the requests waiting to be loaded ("xbox predicted animations") */
s_record_pool *g_animation_cache_requests;
/* when a full request array may next be noted (GetTickCount, every 30 s) */
dword g_animation_cache_request_full_time;
/* whether the cache exists, and whether it streams resources */
bool g_animation_cache_initialized;
bool g_animation_cache_active;

/* how many times the cache has been updated */
long g_animation_cache_update_count;

void animation_cache_process_requests(void);
long animation_cache_allocate_block(s_cache_resource *resource, long allocation_limit, bool flush);
void animation_cache_load_begin(s_animation_cache_load *load, long name, long priority);
bool animation_cache_load_wait(s_animation_cache_load *load);
void __stdcall animation_cache_block_delete(long block_index);
bool __stdcall animation_cache_block_busy(long block_index);
long cache_file_queue_location_read(dword location, long size, void *buffer, dword *bytes_read, bool *done, long type, long priority);
bool async_task_set_priority(long job, long priority);

/* allocates the cache's memory (smaller from stage 2 on) and hands its pages
   to the physical memory */
// @retail 0x123230
void __stdcall animation_cache_memory_initialize(long stage)
{
	long size;

	if (g_animation_cache_physical_memory)
	{
		if (stage > 1)
		{
			size = 0x300000;
			g_animation_cache_page_count = 0x600;
		}
		else
		{
			size = 0x400000;
			g_animation_cache_page_count = 0x800;
		}

		g_animation_cache_memory_size = size;
		g_animation_cache_memory = (dword)physical_memory_malloc_fixed(size, PAGE_READWRITE);
		g_animation_cache_physical_memory->set_page_count(g_animation_cache_page_count);
	}
}

/* takes the cache's pages back from the physical memory */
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

/* the request waiting for a resource, or NONE */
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

/* asks for a resource ahead of its use: queues a request for it, or marks
   its block as recently used if it is loaded already */
// @retail 0x1236f0
void animation_cache_request_resource(s_cache_resource *resource, bool urgent)
{
	if (g_animation_cache_active)
	{
		long priority = (urgent ? 0 : 1) + 1;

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
					g_animation_cache_request_full_time = GetTickCount() + 30000;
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

/* the resource's data, loading it now (and waiting for it) if it is not
   loaded */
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
		animation_cache_load_begin(load, name, 0);
	}
	else
	{
		animation_cache_load_wait(&((s_animation_cache_load *)g_animation_cache_loads->data)[block_index & 0xffff]);
	}
	((s_physical_block *)g_animation_cache_physical_memory->blocks->data)[resource->block_index & 0xffff].time = g_animation_cache_physical_memory->time;
	block = &((s_physical_block *)g_animation_cache_physical_memory->blocks->data)[resource->block_index & 0xffff];
	return (void *)(g_animation_cache_memory + (block->offset << g_animation_cache_physical_memory->page_shift));
}

/* creates the load and request arrays and the physical memory, once */
// @retail 0x123180
void animation_cache_initialize(void)
{
	if (!g_animation_cache_initialized)
	{
		g_animation_cache_initialized = true;
		g_animation_cache_loads = data_new("xbox animation", 0x200, sizeof(s_animation_cache_load), 0, g_memory_virtual_allocator);
		g_animation_cache_requests = data_new("xbox predicted animations", 0x80, sizeof(s_animation_cache_request), 0, g_memory_virtual_allocator);
		g_animation_cache_physical_memory = physical_memory_new("xbox animation cache", 0, 0xb, 0x200, animation_cache_block_delete, animation_cache_block_busy, 0, g_memory_virtual_allocator);
		g_animation_cache_page_count = 0;
		g_animation_cache_memory_size = 0;
		g_animation_cache_memory = 0;
	}
}

/* deletes the load and request arrays and the physical memory */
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

/* starts streaming: empties the load and request arrays and marks them valid */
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

/* stops streaming: frees every block and marks the arrays invalid */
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

/* each update: advances the physical memory's clock and loads what is
   requested */
// @retail 0x123430
void animation_cache_update(void)
{
	if (g_animation_cache_initialized && g_animation_cache_active)
	{
		s_physical_object *physical = g_animation_cache_physical_memory;
		*(long volatile *)&physical->state = 0;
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

/* allocates a block for a resource; when there is no room and flush is set,
   ages every block up to three times to make room */
// @retail 0x1234a0
long animation_cache_allocate_block(s_cache_resource *resource, long allocation_limit, bool flush)
{
	long block_index = physical_memory_allocator_reserve(g_animation_cache_physical_memory, resource->size, allocation_limit);

	if (block_index == NONE && flush)
	{
		long attempts;

		g_animation_cache_physical_memory->delete_proc = animation_cache_block_delete;
		g_animation_cache_physical_memory->busy_proc = NULL;
		attempts = 3;
		while (block_index == NONE && attempts > 0)
		{
			s_physical_object *physical = g_animation_cache_physical_memory;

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

/* allocates a block and a load for a resource at a priority, or NULL */
// @retail 0x123550
s_animation_cache_load *animation_cache_load_new(s_cache_resource *resource, long priority)
{
	long size = resource->size;
	s_physical_object *physical = g_animation_cache_physical_memory;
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

/* starts the async read of a load's resource into its block; a priority 0
   load is waited for */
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
	if (size & 0x1ff)
	{
		size = (size | 0x1ff) + 1;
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
	load->handle = cache_file_queue_location_read(location, size, buffer, NULL, &load->done, 6, read.priority);
	if (priority == 0)
	{
		animation_cache_load_wait(load);
	}
	((s_physical_block *)g_animation_cache_physical_memory->blocks->data)[load->resource->block_index & 0xffff].time = g_animation_cache_physical_memory->time - g_animation_cache_priorities[priority].age;
}

/* waits for a load's read still in flight; whether it had to */
// @retail 0x1237a0
bool animation_cache_load_wait(s_animation_cache_load *load)
{
	bool result = false;

	if (load->handle != NONE)
	{
		if (!load->done)
		{
			async_task_set_priority(load->handle, 8);
			async_wait_until_done(&load->done, false);
			result = true;
		}
		load->handle = NONE;
	}
	return result;
}

/* the physical memory's busy callback: whether a block's read is in flight */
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

/* the physical memory's delete callback: forgets a block's load */
// @retail 0x1238f0
void __stdcall animation_cache_block_delete(long block_index)
{
	s_animation_cache_load *load = &((s_animation_cache_load *)g_animation_cache_loads->data)[block_index & 0xffff];

	animation_cache_load_wait(load);
	load->resource->block_index = NONE;
	record_pool_release(g_animation_cache_loads, block_index);
}

/* how many loads are still reading */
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

/* steps a datum iterator, keeping the current datum */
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

/* turns up to 8 waiting requests into loads (urgent ones first) while the
   async queue is short */
// @retail 0x1239d0
void animation_cache_process_requests(void)
{
	s_record_pool *requests = g_animation_cache_requests;

	if (requests->valid && async_globals.tasks_added <= 25)
	{
		long loads = animation_cache_count_pending_loads();
		s_record_pool_iterator iterator;
		s_data_datum_iterator next_iterator;
		s_animation_cache_request *request;

		iterator.data = requests;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((request = (s_animation_cache_request *)data_iterator_next_calling(&iterator)) != NULL && loads < 8)
		{
			if (request->priority == 1)
			{
				s_cache_resource *resource = request->resource;

				if (!g_animation_cache_active)
				{
					continue;
				}
				if (resource->block_index == NONE)
				{
					s_animation_cache_load *load = animation_cache_load_new(resource, 1);

					if (!load)
					{
						continue;
					}
					animation_cache_load_begin(load, 0x7000180, 1);
				}
				record_pool_release(g_animation_cache_requests, iterator.datum_index);
				loads++;
			}
		}

		next_iterator.data = g_animation_cache_requests;
		next_iterator.index = NONE;
		next_iterator.datum_index = NONE;
		while ((request = (s_animation_cache_request *)request_datum_iterator_next(&next_iterator)) != NULL && loads < 8)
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
					animation_cache_load_begin(load, 0x7000180, priority);
				}
				record_pool_release(g_animation_cache_requests, next_iterator.datum_index);
				loads++;
			}
		}
	}
}
