// @flags /O2 /arch:SSE /Gr
/* The geometry cache reads blocks from map files on demand and fixes up their pointers after each read.
   It frees blocks that have gone unused to make room for new ones. */

#include "allocator_storage.h"

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "data_array.h"
#include "data_slot_walk.h"
#include "geometry_cache.h"
#include "timing_counters_and_fixups.h"
#include "physical_memory.h"
#include "async.h"
#include "main_messages.h"

/* The allocator manages the pages starting at g_geometry_cache_memory. */
extern s_physical_object *g_geometry_cache_physical_memory;
extern dword g_geometry_cache_memory;

/* The group gives the byte offset of its root s_fixup_pointer from the start of the group. */
union u_fixup_address
{
	s_fixup_group *group;
	byte *base;
};

/* Each 12-byte entry tracks a read job at the same index as its physical block. */
struct s_cache_block
{
	short identifier;
	bool done;
	byte priority;
	long job;
	union
	{
		s_geometry_block_info *block;
		u_fixup_address fixups;
	};
};

s_record_pool *g_geometry_cache_entries;

/* During wait frames, required loads become urgent and the last frame waits for them.
   Mode 0 covers all geometry. Mode 1 covers only level structure and lightmaps. */
long g_geometry_cache_wait_frame_count;
long g_geometry_cache_wait_mode;
long g_geometry_cache_missing_structure_count;
bool g_geometry_cache_load_failed;

/* This suppresses explicit wait requests but still allows the final wait frame to block. */
bool g_geometry_cache_wait_disabled = true;

long cache_file_queue_location_read(dword location, long size, void *buffer, dword *bytes_read, bool *done, long type, long priority);
bool async_task_set_priority(long job, long priority);
void async_wait_until_done(bool volatile *done, bool idle);
long async_count_pending_tasks(void);
void geometry_cache_free_all_blocks(void);

static inline s_physical_object *physical_object_get(void)
{
	return g_geometry_cache_physical_memory;
}

static inline s_physical_block *physical_block_get(long index)
{
	return &((s_physical_block *)physical_object_get()->blocks->data)[index & 0xffff];
}

// The cache rounds reads up to a multiple of 512 bytes and returns false if it cannot reserve space.
// Urgent reads and reads that the caller waits for can evict blocks unused for at least 2 frames.
// Other reads can only evict blocks unused for at least 6 frames.
// @retail 0x12e3a0
bool geometry_cache_block_start_read(bool wait, s_geometry_block_info *block, bool urgent, long priority)
{
	bool immediate = wait || urgent;
	long allocation_size = block->block_size;
	long protected_frames = immediate ? 1 : 5;
	long physical_index = physical_memory_allocator_reserve(g_geometry_cache_physical_memory, allocation_size, protected_frames);

	if (physical_index != NONE)
	{
		dword address = (physical_block_get(physical_index)->offset << physical_object_get()->page_shift) + g_geometry_cache_memory;
		long cache_index = datum_new_at_index_with_salt(g_geometry_cache_entries, physical_index);
		s_cache_block *cache_block = &((s_cache_block *)g_geometry_cache_entries->data)[cache_index & 0xffff];
		long size;
	
		cache_block->block = block;
		block->cache_block_index = physical_index;
		cache_block->block->runtime_linked = false;
		size = block->block_size;
		if (size & 0x1ff)
		{
			size = (size | 0x1ff) + 1;
		}
		long file_location = block->block_offset;
		/* The unused read of the owner tag and the next two bytes matches the original's code. */
		volatile long owner_tag_data = *(long *)((byte *)block + 0x18);
		cache_block->job = cache_file_queue_location_read(file_location, size, (void *)address, NULL, &cache_block->done, 4, priority);
		cache_block->priority = (byte)priority;
		return true;
	}
	return false;
}

// Returns true once the block is linked. Bit 0 requests a wait, bit 1 starts a read if needed,
// bit 2 makes the block optional and bit 3 requests a background read. Higher priorities run first.
// If a required load gets no space, g_geometry_cache_load_failed signals the need for recovery.
// @retail 0x12de70
bool geometry_cache_block_acquire(s_geometry_block_info *block, dword flags)
{
	bool result = false;

	if (block->runtime_linked)
	{
		physical_block_get(block->cache_block_index)->time = physical_object_get()->time;
		result = true;
	}
	else if (block->section_data_size > 0 && block->resource_data_size >= 0)
	{
		bool wait = flags & 1;
		bool optional = (flags >> 2) & 1;
		bool load = (flags >> 1) & 1;
		bool background = (flags >> 3) & 1;
		bool urgent = false;
		bool structure = false;
		dword group_tag = *(dword *)&g_tag_instances[block->owner_tag_index];
		long priority;

		if (group_tag == 'ltmp' || group_tag == 'sbsp')
		{
			structure = true;
		}
		if (g_geometry_cache_wait_disabled)
		{
			wait = false;
		}

		if (g_geometry_cache_wait_frame_count > 0 && load && !optional && !wait)
		{
			if (g_geometry_cache_wait_mode == 0 || g_geometry_cache_wait_mode == 1 && structure)
			{
				urgent = true;
			}
			if (g_geometry_cache_wait_frame_count == 1 && urgent)
			{
				wait = true;
			}
		}

		if (urgent)
		{
			priority = 2;
		}
		else if (wait)
		{
			priority = 7;
		}
		else if (background)
		{
			priority = 5;
		}
		else
		{
			priority = !optional + 1;
		}

		if (block->cache_block_index == NONE && load)
		{
			geometry_cache_block_start_read(wait, block, urgent, priority);
		}

		long physical_index = block->cache_block_index;
		if (physical_index != NONE)
		{
			s_cache_block *cache_block = &((s_cache_block *)g_geometry_cache_entries->data)[physical_index & 0xffff];

			bool done = cache_block->done;
			physical_block_get(physical_index)->time = physical_object_get()->time;
			if (!done)
			{
				if (priority > cache_block->priority)
				{
					/* The job jumps to priority 7, but the cache records the requested priority. */
					async_task_set_priority(cache_block->job, 7);
					cache_block->priority = (byte)priority;
				}
				if (wait)
					async_wait_until_done(&cache_block->done, true);
			}
			if (cache_block->done)
			{
				result = true;
				if (!block->runtime_linked)
				{
					fixup_group_apply((s_fixup_group *)block, (byte *)(physical_block_get(block->cache_block_index)->offset << physical_object_get()->page_shift) + g_geometry_cache_memory);
					block->runtime_linked = true;
				}
			}
		}
		else if (!optional && load)
		{
			g_geometry_cache_load_failed = true;
		}
		if (!result && structure)
		{
			g_geometry_cache_missing_structure_count++;
		}
	}
	return result;
}

/* Each 8-byte request identifies a block expected to be needed soon. */
struct s_pending_block
{
	short identifier;
	byte unknown02[2];
	s_geometry_block_info *block;
};

s_record_pool *g_geometry_cache_requests;
dword g_geometry_cache_requests_full_time;

// Returns true only for a block already linked and still in the cache. Other valid blocks can enter
// the request list. During wait frames after a campaign loads from a profile, the cache tries to
// acquire an unlinked block immediately but still returns false.
// @retail 0x12dcb0
bool geometry_block_touch_or_request(s_geometry_block_info *block)
{
	bool result = false;

	if (block && block->section_data_size > 0 && block->resource_data_size >= 0)
	{
		if (block->runtime_linked)
		{
			if (block->cache_block_index != NONE)
			{
				result = true;
				physical_block_get(block->cache_block_index)->time = physical_object_get()->time;
			}
			else
			{
				block->runtime_linked = false;
			}
		}
		else if (g_geometry_cache_wait_frame_count > 0 && g_allocator_storage.state.was_loaded_from_profile)
		{
			geometry_cache_block_acquire(block, 3);
		}
		else if (!(block->flags & 4))
		{
			long pending_index = record_pool_allocate(g_geometry_cache_requests);

			if (pending_index != NONE)
			{
				((s_pending_block *)g_geometry_cache_requests->data)[pending_index & 0xffff].block = block;
				block->flags |= 4;
			}
			/* The list is full. The time is noted at most every 30 seconds and has no other effect. */
			else if (GetTickCount() > g_geometry_cache_requests_full_time)
			{
				g_geometry_cache_requests_full_time = GetTickCount() + 30000;
			}
		}
	}
	return result;
}

long g_geometry_cache_last_recovery_time;

void __stdcall geometry_cache_block_on_freed(long block_index);
bool __stdcall geometry_cache_block_busy(long block_index);

/* This callback returns 0 for every block. The allocator uses its own state to choose pages. */
static byte __stdcall geometry_cache_block_state(long block_index)
{
	return 0;
}

// The cache holds 512 entries and 350 pending requests. The allocator gets its 4096-byte pages
// when geometry_cache_memory_initialize runs.
// @retail 0x12d8b0
void geometry_cache_initialize(void)
{
	g_geometry_cache_entries = data_new_inlined("xbox geometry", 0x200, sizeof(s_cache_block), 0, g_memory_virtual_allocator);
	g_geometry_cache_requests = data_new_inlined("xbox predicted geometry", 0x15e, sizeof(s_pending_block), 0, g_memory_virtual_allocator);
	g_geometry_cache_physical_memory = physical_memory_new("xbox geometry cache", 0, 0xc, 0x200, geometry_cache_block_on_freed, geometry_cache_block_busy, geometry_cache_block_state, g_memory_virtual_allocator);
}

// @retail 0x12d970
void geometry_cache_dispose(void)
{
	if (g_geometry_cache_entries)
	{
		data_dispose(g_geometry_cache_entries);
		g_geometry_cache_entries = NULL;
	}
	if (g_geometry_cache_requests)
	{
		data_dispose(g_geometry_cache_requests);
		g_geometry_cache_requests = NULL;
	}
	if (g_geometry_cache_physical_memory)
	{
		g_geometry_cache_physical_memory->allocator->deallocate(g_geometry_cache_physical_memory);
		g_geometry_cache_physical_memory = NULL;
	}
}

// Empties the entries and the request list and opens both for use in a new map.
// @retail 0x12daf0
void geometry_cache_initialize_for_new_map(void)
{
	g_geometry_cache_wait_frame_count = 0;
	g_geometry_cache_load_failed = false;
	g_geometry_cache_last_recovery_time = 0;
	if (g_geometry_cache_entries)
	{
		g_geometry_cache_entries->valid = true;
		record_pool_release_all(g_geometry_cache_entries);
	}
	if (g_geometry_cache_requests)
	{
		g_geometry_cache_requests->valid = true;
		record_pool_release_all(g_geometry_cache_requests);
	}
}

// Frees every block and closes the entries and the request list until the next map.
// @retail 0x12db40
void geometry_cache_dispose_from_old_map(void)
{
	physical_memory_new_frame(g_geometry_cache_physical_memory);
	geometry_cache_free_all_blocks();
	if (g_geometry_cache_entries)
	{
		g_geometry_cache_entries->valid = false;
	}
	if (g_geometry_cache_requests)
	{
		g_geometry_cache_requests->valid = false;
	}
}

// Only unfinished reads count toward the prediction limit. Requests still on the list do not.
// @retail 0x12dba0
long geometry_cache_count_loading_blocks(void)
{
	long count = 0;

	if (g_geometry_cache_requests->valid)
	{
		s_record_pool_iterator iterator;
		s_cache_block *cache_block;

		iterator.data = g_geometry_cache_entries;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((cache_block = (s_cache_block *)data_iterator_next_inlined(&iterator)) != NULL)
		{
			if (!cache_block->done)
			{
				count++;
			}
		}
	}
	return count;
}

/* The cache skips predictions when the task counter exceeds 25. It starts with the number of
   unfinished reads and stops at 5. Each request it tries leaves the list and counts even if
   the block is already loaded or the optional load fails. */
// @retail 0x12dc10
void geometry_cache_load_predicted_blocks(void)
{
	s_record_pool *pending_blocks = g_geometry_cache_requests;

	if (pending_blocks->valid && async_globals.tasks_added <= 25)
	{
		long requests = geometry_cache_count_loading_blocks();
		struct
		{
			s_pending_block *motion_sample;
			s_record_pool_iterator pool_iterator;
		} request_cursor;

		request_cursor.pool_iterator.data = pending_blocks;
		request_cursor.pool_iterator.index = NONE;
		request_cursor.pool_iterator.datum_index = NONE;
		while ((request_cursor.motion_sample = (s_pending_block *)data_iterator_next_calling(&request_cursor.pool_iterator)) != NULL && requests < 5)
		{
			geometry_cache_block_acquire(request_cursor.motion_sample->block, 6);
			byte *block_flags = &request_cursor.motion_sample->block->flags;
			*block_flags &= ~4;
			record_pool_release(g_geometry_cache_requests, request_cursor.pool_iterator.datum_index);
			requests++;
		}
	}
}

/* Bit 2 marks a block on the prediction list. */
static __forceinline void geometry_block_clear_predicted_flag(byte *block_flags)
{
	*block_flags &= ~4;
}

// Takes a geometry block off the request list and frees its memory.
// @retail 0x12ddd0
void geometry_cache_block_unload(s_geometry_block_info *block)
{
	if (block->flags & 4)
	{
		s_record_pool_iterator iterator;
		s_pending_block *pending;

		iterator.data = g_geometry_cache_requests;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((pending = (s_pending_block *)slot_walk_advance(&iterator)) != NULL)
		{
			if (block == pending->block)
			{
				record_pool_release(g_geometry_cache_requests, iterator.datum_index);
				break;
			}
		}
	}
	geometry_block_clear_predicted_flag(&block->flags);
	if (block->cache_block_index != NONE)
	{
		g_geometry_cache_physical_memory->block_delete(block->cache_block_index);
		block->cache_block_index = NONE;
		block->runtime_linked = false;
	}
}

// Frees every geometry block and empties the request list.
// @retail 0x12e0c0
void geometry_cache_free_all_blocks(void)
{
	if (g_geometry_cache_physical_memory)
	{
		D3DDevice_KickPushBuffer();
		D3DDevice_IsBusy();
		physical_memory_flush(g_geometry_cache_physical_memory);
		if (g_geometry_cache_requests->valid)
		{
			s_record_pool_iterator iterator;
			s_pending_block *pending;

			iterator.data = g_geometry_cache_requests;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while ((pending = (s_pending_block *)data_iterator_next_calling(&iterator)) != NULL)
			{
				byte *block_flags = &pending->block->flags;
				*block_flags &= ~4;
				record_pool_release(g_geometry_cache_requests, iterator.datum_index);
			}
		}
	}
}

/* Unloads one tag's cached blocks, including reads in progress. The second pass removes remaining
   requests for the tag without clearing bit 2 on those blocks. */
// @retail 0x12e150
void geometry_cache_unload_tag_blocks(long tag_index)
{
	D3DDevice_KickPushBuffer();
	D3DDevice_IsBusy();
	if (g_geometry_cache_entries && g_geometry_cache_entries->valid)
	{
		s_record_pool_iterator iterator;
		s_cache_block *cache_block;
		s_pending_block *pending;

		iterator.data = g_geometry_cache_entries;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((cache_block = (s_cache_block *)data_iterator_next_calling(&iterator)) != NULL)
		{
			if (*(long *)&cache_block->block->owner_tag_index == tag_index)
			{
				geometry_cache_block_unload(cache_block->block);
			}
		}

		iterator.data = g_geometry_cache_requests;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((pending = (s_pending_block *)data_iterator_next_calling(&iterator)) != NULL)
		{
			if (*(long *)&pending->block->owner_tag_index == tag_index)
			{
				record_pool_release(g_geometry_cache_requests, iterator.datum_index);
			}
		}
	}
}

static inline s_cache_block *geometry_cache_block_get(long index)
{
	return &((s_cache_block *)g_geometry_cache_entries->data)[index & 0xffff];
}

/* Blocks used this frame or still loading stay in the cache. For linked blocks under 5 frames old,
   the cache also checks whether the graphics device still uses their resources.
   The repeated lookup matches the original's code. */
// @retail 0x12e210
bool __stdcall geometry_cache_block_busy(long block_index)
{
	s_cache_block *cache_block = geometry_cache_block_get(block_index);
	s_physical_block *physical_block = physical_block_get(block_index);
	long age = physical_object_get()->time - physical_block->time;
	bool result = false;

	if (age == 0)
	{
		return true;
	}
	if (!cache_block->done)
	{
		return true;
	}
	if (age < 5 && cache_block->block->runtime_linked)
	{
		result = fixup_group_has_resource((s_fixup_group *)geometry_cache_block_get(block_index)->block, (byte *)(physical_block->offset << physical_object_get()->page_shift) + g_geometry_cache_memory);
	}
	return result;
}

static inline u_fixup_address geometry_cache_fixups(s_cache_block const *entry)
{
	return entry->fixups;
}

// Before unlinking, the cache waits for the read and checks graphics work only for linked blocks
// under 5 frames old. A block used this frame must first be dated one frame earlier or the busy
// check will never clear.
// @retail 0x12e290
void __stdcall geometry_cache_block_on_freed(long block_index)
{
	s_cache_block *cache_block = geometry_cache_block_get(block_index);

	if (cache_block->block)
	{
		s_physical_block *physical_block = physical_block_get(block_index);

		long *last_used_frame = &physical_block->time;
		if (*last_used_frame == physical_object_get()->time)
		{
			*last_used_frame = physical_object_get()->time - 1;
		}
		while (geometry_cache_block_busy(block_index))
		{
			async_globals.tasks_added = async_count_pending_tasks();
			if (cache_block->block->runtime_linked)
			{
				fixup_group_release_resources(geometry_cache_fixups(cache_block).group, (byte *)(physical_block_get(block_index)->offset << physical_object_get()->page_shift) + g_geometry_cache_memory);
			}
		}
		if (cache_block->block->runtime_linked)
		{
			s_fixup_pointer *pointer = (s_fixup_pointer *)(cache_block->fixups.base + cache_block->fixups.group->pointer_offset);

			pointer->count = 0;
			pointer->pointer = NULL;
			cache_block->block->runtime_linked = false;
		}
		cache_block->block->cache_block_index = NONE;
	}
	record_pool_release(g_geometry_cache_entries, block_index);
}

bool game_loop_running();
bool game_mode_uses_network();

/* Recovery checks the playback flag maintained in cutscene_state.cpp. */
struct s_scripted_scene_flags_view
{
	byte unknown00[5];
	bool is_playing;
};
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

bool g_geometry_cache_recovery_enabled = true;

/* Outside cutscenes and wait frames, an offline campaign can recover once a minute if a required
   load fails and fewer than 85% of pages are busy or at most 5 frames old. Recovery alerts the first
   local player, clears the cache and starts 3 wait frames for all required geometry. */
// @retail 0x12e480
void geometry_cache_recover_from_failed_loads(void)
{
	if (g_geometry_cache_recovery_enabled && g_geometry_cache_load_failed)
	{
		if (g_geometry_cache_wait_frame_count <= 0 && (!g_cutscene_globals || !((s_scripted_scene_flags_view *)g_cutscene_globals)->is_playing) && game_loop_running() &&
			g_current_game_options->state == 1 && !game_mode_uses_network())
		{
			dword time = GetTickCount();

			if (!g_geometry_cache_last_recovery_time || time - g_geometry_cache_last_recovery_time >= 60000)
			{
				long page_count = g_geometry_cache_physical_memory->page_count;

				if ((real)physical_memory_used_pages(g_geometry_cache_physical_memory, 5) / (real)page_count < 0.85f)
				{
					if (g_current_game_options->state == 1)
					{
						hud_messages_clear_all();
						main_print_message(local_player_first_index(), 0xf0006a3);
					}
					geometry_cache_free_all_blocks();
					g_geometry_cache_wait_mode = 0;
					g_geometry_cache_wait_frame_count = 3;
					g_geometry_cache_last_recovery_time = time;
				}
			}
		}
		g_geometry_cache_load_failed = false;
	}
}

/* Each frame advances the cache clock and resets allocation limits before predicted reads and
   recovery from failed loads. */
// @retail 0x12dd80
void geometry_cache_update(void)
{
	s_physical_object *physical = g_geometry_cache_physical_memory;

	if (physical)
	{
		if (physical->time == 0x7fffffff)
		{
			physical_memory_reset_time(physical);
		}
		else
		{
			physical->time++;
		}
		for (short i = 0; i < 8; i++)
		{
			physical->limits[i] = 0x7fffffff;
		}
		geometry_cache_load_predicted_blocks();
		geometry_cache_recover_from_failed_loads();
	}
}
