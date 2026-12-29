// @flags /O2 /arch:SSE /Gr
/* The geometry cache reads blocks from map files on demand and ahead of time.
   It holds models, level geometry, lightmaps (baked lighting) and animation data for sounds.
   It frees blocks that have gone unused to make room for new ones.

   A tag is a map asset. Each of its block records describes where to find the data and how to link it.
   geometry_cache_block_acquire links a block by turning offsets into pointers after the read ends.
   geometry_block_touch_or_request can queue a prediction, a request to load a block before it is needed.
   Start at geometry_cache_update, at the end, for predicted reads and recovery from failed loads. */

#include "game_state_memory.h"
#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "data_array.h"
#include "layout_checks.h"
#include "data_slot_walk.h"
#include "geometry_cache.h"
#include "geometry_fixups.h"
#include "physical_memory.h"
#include "async.h"
#include "main_messages.h"
#include "geometry_cache_blocks.h"
#include "hud_message_display.h"
#include "geometry_cache_memory.h"
#include "cache_file_reads.h"
#include "record_pool.h"
#include "game_loop_status.h"
#include "game_loop.h"
#include "cutscene_state.h"

enum
{
	k_geometry_cache_maximum_blocks = 0x200,
	k_geometry_cache_maximum_requests = 0x15e,
	k_geometry_cache_urgent_protected_frames = 1,
	k_geometry_cache_normal_protected_frames = 5,
	k_geometry_cache_gpu_busy_frame_limit = 5,
	k_geometry_cache_prediction_task_limit = 25,
	k_geometry_cache_prediction_load_limit = 5,
	k_geometry_cache_recovery_cooldown_ms = 60000,
	k_geometry_cache_recovery_wait_frames = 3,
	_tag_code_lightmap = 'ltmp',
	_tag_code_structure_bsp = 'sbsp',  // The geometry of one section of the level.
	_geometry_read_priority_optional = 1,
	_geometry_read_priority_required = 2,
	_geometry_read_priority_raised = 5,
	_geometry_read_priority_wait = 7
};

// This flag belongs to the block. The same bit in an acquire request means the read is optional.
#define k_geometry_block_predicted_flag 4
#define k_geometry_cache_requests_full_cooldown_ms 30000
#define k_geometry_cache_recovery_used_fraction 0.85f

CHECK_SIZE(s_geometry_block_info, 0x24);
CHECK_OFFSET(s_geometry_block_info, owner_tag_index, 0x18);
CHECK_OFFSET(s_geometry_block_info, cache_block_index, 0x20);

/* Both addresses point to the block record in the tag. The loader reads its list of pointer
   adjustments (fixups) through s_fixup_group. Unloading uses owner_tag_section_offset
   to find the root s_fixup_pointer in the tag, measured in bytes from the group. */
union u_fixup_address
{
	s_fixup_group *group;
	byte *base;
};

// One cache entry: the state of a block's read and a pointer to the block's record in the tag.
// The cache entry and physical block share a slot and salt (the value that identifies this use of the slot).
// The physical block records which pages hold the loaded bytes.
// done is set when the read ends, even after a failed seek or short read.
// priority is the highest caller priority recorded for the read. The queue can get a higher priority.
// job is a separate async task ID.
// The pools store raw bytes. Each lookup casts them to the record type for that pool.
struct s_cache_block
{
	short salt;
	bool done;
	byte priority;
	long job;
	union
	{
		s_geometry_block_info *block;
		u_fixup_address fixups;
	};
};

CHECK_SIZE(s_cache_block, 0xc);

s_record_pool *g_geometry_cache_entries;

// The number of frames left in a loading wait, or zero without one. render_draw_game_views counts it down.
// During the wait, the wait mode selects which required loads become urgent. On the last frame, when
// the count is 1, geometry_cache_block_acquire waits for each such read as the caller requests it.
// render_draw_and_present_frame shows no new picture while the count is above zero.
long g_geometry_cache_wait_frame_count;
long g_geometry_cache_wait_mode;  // e_cache_wait_mode
// Counts failed attempts to acquire level geometry or lightmaps of valid size in this view.
// Repeated checks of the same block count separately even while its read is in progress.
long g_geometry_cache_missing_structure_count;
bool g_geometry_cache_load_failed;

/* This suppresses explicit wait requests but still allows the final wait frame to block. */
bool g_geometry_cache_wait_disabled = true;

void geometry_cache_free_all_blocks(void);

// Returns the allocator that owns the geometry pages.
static inline s_page_cache_allocator *geometry_cache_allocator_get(void)
{
	return g_geometry_cache_physical_memory;
}

// Returns the allocation in the cache entry's slot, without checking its salt.
static inline s_physical_block *physical_block_get(long index)
{
	return &((s_physical_block *)geometry_cache_allocator_get()->blocks->data)[index & k_record_pool_index_mask];
}

// Reserves space and returns true after queuing the read, rounded up to 512-byte sectors.
// Returns false if the reservation fails. Only idle blocks are eligible for eviction
// after 2 unused frames for urgent reads or waits, 6 for other reads.
// @retail 0x12e3a0
bool geometry_cache_block_start_read(bool wait, s_geometry_block_info *block, bool urgent, long priority)
{
	bool use_short_protection = wait || urgent;
	long allocation_size = block->block_size;
	long protected_frames = use_short_protection ?
		k_geometry_cache_urgent_protected_frames : k_geometry_cache_normal_protected_frames;
	// A reservation needs both pages and a block record. A failure this frame can
	// rule out another request of the same size or larger with the same protection.
	long physical_index = physical_memory_allocator_reserve(g_geometry_cache_physical_memory,
		allocation_size, protected_frames);

	if (physical_index != NONE)
	{
		// The allocator counts pages. The file reader needs the byte address of the first page.
		dword address =
			(physical_block_get(physical_index)->offset << geometry_cache_allocator_get()->page_shift) +
			g_geometry_cache_memory;
		long cache_index = datum_new_at_index_with_salt(g_geometry_cache_entries, physical_index);
		s_cache_block *cache_block = &((s_cache_block *)g_geometry_cache_entries->data)[cache_index & k_record_pool_index_mask];
		long size;

		cache_block->block = block;
		block->cache_block_index = physical_index;
		cache_block->block->runtime_linked = false;
		size = block->block_size;
		if (size & (k_cache_file_sector_size - 1))
		{
			size = (size | (k_cache_file_sector_size - 1)) + 1;
		}
		long file_location = block->block_offset;
		/* The unused read covers both halves of the owner tag index to match the original's code.
		   The low word selects the slot. The high word also matters when unloading the tag. */
		volatile long owner_tag_index = block->owner_tag_index;
		cache_block->job = cache_file_queue_location_read(file_location, size, (void *)address,
			NULL, &cache_block->done, _async_category_geometry, priority);
		cache_block->priority = (byte)priority;
		return true;
	}
	return false;
}

// Starts or checks a read and returns true once the block's pointers are set.
// A failed seek or short read also sets done. The cache never checks the byte count.
// Bits 0 through 3 request a wait, a read, an optional load and higher priority, respectively.
// Bit 3 has no effect on urgent reads or reads the caller waits for. Higher priorities run first.
// Explicit waits are disabled by default. A failed reservation for a required read
// sets g_geometry_cache_load_failed.
// @retail 0x12de70
bool geometry_cache_block_acquire(s_geometry_block_info *block, dword flags)
{
	bool result = false;

	// Updating a ready block's timestamp protects it from eviction this frame.
	if (block->runtime_linked)
	{
		physical_block_get(block->cache_block_index)->time = geometry_cache_allocator_get()->time;
		result = true;
	}
	else if (block->section_data_size > 0 && block->resource_data_size >= 0)
	{
		bool wait = flags & k_geometry_block_wait_flag;
		bool optional = (flags >> _geometry_block_optional_bit) & 1;
		bool load = (flags >> _geometry_block_read_bit) & 1;
		bool raised_priority = (flags >> _geometry_block_raised_priority_bit) & 1;
		bool urgent = false;
		bool structure = false;
		dword group_tag = g_tag_instances[block->owner_tag_index_low].group_tag;
		long priority;

		// A structure-only wait includes the lightmap for the level.
		if (group_tag == _tag_code_lightmap || group_tag == _tag_code_structure_bsp)
		{
			structure = true;
		}
		if (g_geometry_cache_wait_disabled)
		{
			wait = false;
		}

		// A loading wait can still block on its final frame when explicit waits are disabled.
		if (g_geometry_cache_wait_frame_count > 0 && load && !optional && !wait)
		{
			if (g_geometry_cache_wait_mode == _cache_wait_for_everything ||
				g_geometry_cache_wait_mode == _cache_wait_for_structure && structure)
			{
				urgent = true;
			}
			if (g_geometry_cache_wait_frame_count == 1 && urgent)
			{
				wait = true;
			}
		}

		// An urgent allocation can evict idle blocks sooner. Even on the last wait frame,
		// an urgent read starts at required priority.
		if (urgent)
		{
			priority = _geometry_read_priority_required;
		}
		else if (wait)
		{
			priority = _geometry_read_priority_wait;
		}
		else if (raised_priority)
		{
			priority = _geometry_read_priority_raised;
		}
		else
		{
			priority = !optional + (long)_geometry_read_priority_optional;
		}

		// Starting a read leaves any prediction for this block on the request list.
		if (block->cache_block_index == NONE && load)
		{
			geometry_cache_block_start_read(wait, block, urgent, priority);
		}

		// A caller checking availability can join an existing read.
		long physical_index = block->cache_block_index;
		if (physical_index != NONE)
		{
			s_cache_block *cache_block = &((s_cache_block *)g_geometry_cache_entries->data)[physical_index & k_record_pool_index_mask];

			bool done = cache_block->done;
			physical_block_get(physical_index)->time = geometry_cache_allocator_get()->time;
			if (!done)
			{
				if (priority > cache_block->priority)
				{
					/* The cache asks for wait priority (7). It records the caller's requested priority
					   even if the job has already left the queue. */
					async_task_set_priority(cache_block->job, _geometry_read_priority_wait);
					cache_block->priority = (byte)priority;
				}
				if (wait)
					async_wait_until_done(&cache_block->done, true);
			}

			// The read can finish between checks even without a wait.
			// The first caller to see completion links the block.
			if (cache_block->done)
			{
				result = true;
				if (!block->runtime_linked)
				{
					// block is the fixup group. Using it directly avoids reloading the pointer from the cache entry.
					fixup_group_apply((s_fixup_group *)block,
						(byte *)(physical_block_get(block->cache_block_index)->offset <<
							geometry_cache_allocator_get()->page_shift) +
						g_geometry_cache_memory);
					block->runtime_linked = true;
				}
			}
		}
		else if (!optional && load)
		{
			g_geometry_cache_load_failed = true;
		}

		// Only misses on level geometry and lightmaps that passed the size checks count.
		// Repeated checks for the same block count separately.
		if (!result && structure)
		{
			g_geometry_cache_missing_structure_count++;
		}
	}
	return result;
}

// A prediction holds only the block to request and reserves no pages itself.
struct s_pending_block
{
	short salt;
	byte padding_after_salt[2];
	s_geometry_block_info *block;
};

CHECK_SIZE(s_pending_block, 8);
CHECK_OFFSET(s_pending_block, block, 4);

s_record_pool *g_geometry_cache_requests;
// Millisecond deadline. A full request list sets it 30 seconds ahead only after the old deadline passes.
dword g_geometry_cache_requests_full_time;

// Keeps a loaded block in the cache by marking it as used this frame, or asks for a missing one to be loaded.
// Returns true only when it marks an already linked block as used. A null block,
// a nonpositive section size or a negative resource size returns false without changes.
// After those checks, a linked block with no cache slot loses its link without a request.
// An unlinked block can enter the prediction list for a later read. The call returns
// false even if the cache requests the block directly and links it right away.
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
				physical_block_get(block->cache_block_index)->time = geometry_cache_allocator_get()->time;
			}
			else
			{
				block->runtime_linked = false;
			}
		}
		// During a wait, was_loaded_from_profile selects a direct request instead of a prediction.
		// On the console, game_state_load_from_profile sets it even if the full read fails.
		else if (g_geometry_cache_wait_frame_count > 0 && g_game_state_globals.was_loaded_from_profile)
		{
			geometry_cache_block_acquire(block, k_geometry_block_read_and_wait);
		}
		else if (!(block->flags & k_geometry_block_predicted_flag))
		{
			long pending_index = record_pool_allocate(g_geometry_cache_requests);

			if (pending_index != NONE)
			{
				((s_pending_block *)g_geometry_cache_requests->data)[pending_index & k_record_pool_index_mask].block = block;
				block->flags |= k_geometry_block_predicted_flag;
			}
			// The comparison is unsigned. If adding 30 seconds wraps the deadline below
			// the current tick count, the next failed request can update it immediately.
			// Nothing else uses it.
			else if (GetTickCount() > g_geometry_cache_requests_full_time)
			{
				g_geometry_cache_requests_full_time = GetTickCount() + k_geometry_cache_requests_full_cooldown_ms;
			}
		}
	}
	return result;
}

long g_geometry_cache_last_recovery_time;

void __stdcall geometry_cache_block_on_freed(long block_index);
bool __stdcall geometry_cache_block_busy(long block_index);

// Returns zero for every block. The allocator chooses pages without consulting this callback.
static byte __stdcall geometry_cache_block_state(long block_index)
{
	return 0;
}

// Creates the cache entry table, the prediction table and the page allocator.
// geometry_cache_memory_initialize supplies the pages they manage.
// @retail 0x12d8b0
void geometry_cache_initialize(void)
{
	g_geometry_cache_entries = data_new_inlined("xbox geometry", k_geometry_cache_maximum_blocks,
		sizeof(s_cache_block), 0, g_memory_virtual_allocator);
	g_geometry_cache_requests = data_new_inlined("xbox predicted geometry", k_geometry_cache_maximum_requests,
		sizeof(s_pending_block), 0, g_memory_virtual_allocator);
	g_geometry_cache_physical_memory = physical_memory_new("xbox geometry cache", 0, k_geometry_cache_page_shift,
		k_geometry_cache_maximum_blocks, geometry_cache_block_on_freed, geometry_cache_block_busy,
		geometry_cache_block_state, g_memory_virtual_allocator);
}

// Releases both record pools and the page allocator if allocated.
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

// Returns the number of unfinished block reads, or zero when the request list is closed.
// This count goes toward the prediction limit. A prediction alone adds nothing,
// but a read started for its block counts even while the prediction is still listed.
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

/* Tries predicted blocks as optional reads and removes each request it tries, even on failure.
   Skips the pass if the async task count exceeds 25 on entry. This count includes
   tasks pending at the last recount and all submissions since, even finished ones.
   Unfinished geometry reads and attempts this pass share a limit of 5. */
// @retail 0x12dc10
void geometry_cache_load_predicted_blocks(void)
{
	s_record_pool *pending_blocks = g_geometry_cache_requests;

	if (pending_blocks->valid && async_globals.tasks_added <= k_geometry_cache_prediction_task_limit)
	{
		long reads_and_attempts = geometry_cache_count_loading_blocks();
		struct
		{
			s_pending_block *pending_block;
			s_record_pool_iterator pool_iterator;
		} request_cursor;

		request_cursor.pool_iterator.data = pending_blocks;
		request_cursor.pool_iterator.index = NONE;
		request_cursor.pool_iterator.datum_index = NONE;
		while ((request_cursor.pending_block =
			(s_pending_block *)data_iterator_next_calling(&request_cursor.pool_iterator)) != NULL &&
			reads_and_attempts < k_geometry_cache_prediction_load_limit)
		{
			geometry_cache_block_acquire(request_cursor.pending_block->block,
				k_geometry_block_read_flag | k_geometry_block_optional_flag);
			byte *block_flags = &request_cursor.pending_block->block->flags;
			*block_flags &= ~k_geometry_block_predicted_flag;
			record_pool_release(g_geometry_cache_requests, request_cursor.pool_iterator.datum_index);
			reads_and_attempts++;
		}
	}
}

// Allows a new prediction for this block.
static __forceinline void geometry_block_clear_predicted_flag(byte *block_flags)
{
	*block_flags &= ~k_geometry_block_predicted_flag;
}

// Removes a pending request if found and frees the block if it has a cache slot.
// Only a block with the prediction flag set prompts a search. The flag is always cleared.
// The allocator's deletion callback waits for any read to finish.
// @retail 0x12ddd0
void geometry_cache_block_unload(s_geometry_block_info *block)
{
	if (block->flags & k_geometry_block_predicted_flag)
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

// Frees all cached geometry and empties the open request list.
// Without the page allocator both steps are skipped.
// @retail 0x12e0c0
void geometry_cache_free_all_blocks(void)
{
	if (g_geometry_cache_physical_memory)
	{
		// Sends the waiting draw commands to the graphics chip, so that it can finish with the blocks. The answer of
		// the second call is not used.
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
				*block_flags &= ~k_geometry_block_predicted_flag;
				record_pool_release(g_geometry_cache_requests, iterator.datum_index);
			}
		}
	}
}

// Waits for one tag's reads, frees its blocks and removes its pending requests.
// Call this before unloading the tag. Both passes require an open cache entry table.
// @retail 0x12e150
void geometry_cache_unload_tag_blocks(long tag_index)
{
	// Starts the waiting draw commands, as in geometry_cache_free_all_blocks.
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
			if (cache_block->block->owner_tag_index == tag_index)
			{
				geometry_cache_block_unload(cache_block->block);
			}
		}

		// Predictions with no cache entry leave the list with their predicted flag still set.
		iterator.data = g_geometry_cache_requests;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((pending = (s_pending_block *)data_iterator_next_calling(&iterator)) != NULL)
		{
			if (pending->block->owner_tag_index == tag_index)
			{
				record_pool_release(g_geometry_cache_requests, iterator.datum_index);
			}
		}
	}
}

// Returns the cache entry in the physical block's slot, without checking its salt.
static inline s_cache_block *geometry_cache_block_get(long index)
{
	return &((s_cache_block *)g_geometry_cache_entries->data)[index & k_record_pool_index_mask];
}

/* Tells the allocator whether the block must stay in the cache. Blocks still loading or used
   this frame stay. For linked blocks last used fewer than 5 frames ago, a busy vertex buffer
   also prevents eviction. Only vertex stream fixups (type 2) with an offset other than NONE count.
   The lookup repeats to match the original's code. */
// @retail 0x12e210
bool __stdcall geometry_cache_block_busy(long block_index)
{
	s_cache_block *cache_block = geometry_cache_block_get(block_index);
	s_physical_block *physical_block = physical_block_get(block_index);
	long age = geometry_cache_allocator_get()->time - physical_block->time;
	bool result = false;

	if (age == 0)
	{
		return true;
	}
	if (!cache_block->done)
	{
		return true;
	}
	if (age < k_geometry_cache_gpu_busy_frame_limit && cache_block->block->runtime_linked)
	{
		result = fixup_group_is_busy(geometry_cache_block_get(block_index)->fixups.group,
			(byte *)(physical_block->offset << geometry_cache_allocator_get()->page_shift) + g_geometry_cache_memory);
	}
	return result;
}

// Returns the address of the block record in the tag. The loaded bytes live separately in the cache.
static inline u_fixup_address geometry_cache_fixups(s_cache_block const *entry)
{
	return entry->fixups;
}

// Waits for the read to finish, unlinks the block and releases the cache entry.
// A block used this frame must first be dated one frame earlier or it stays busy.
// For linked blocks last used fewer than 5 frames ago, a busy buffer triggers a wait
// for every vertex buffer with a vertex stream fixup (type 2) and an offset other than NONE.
// @retail 0x12e290
void __stdcall geometry_cache_block_on_freed(long block_index)
{
	s_cache_block *cache_block = geometry_cache_block_get(block_index);

	if (cache_block->block)
	{
		s_physical_block *physical_block = physical_block_get(block_index);

		long *last_used_frame = &physical_block->time;
		if (*last_used_frame == geometry_cache_allocator_get()->time)
		{
			*last_used_frame = geometry_cache_allocator_get()->time - 1;
		}

		while (geometry_cache_block_busy(block_index))
		{
			async_globals.tasks_added = async_count_pending_tasks();
			if (cache_block->block->runtime_linked)
			{
				fixup_group_wait_until_idle(geometry_cache_fixups(cache_block).group,
					(byte *)(physical_block_get(block_index)->offset << geometry_cache_allocator_get()->page_shift) +
						g_geometry_cache_memory);
			}
		}

		// The tag's root points into the pages the allocator is about to reuse.
		if (cache_block->block->runtime_linked)
		{
			s_fixup_pointer *root = (s_fixup_pointer *)(cache_block->fixups.base + cache_block->fixups.group->owner_tag_section_offset);

			root->count = 0;
			root->pointer = NULL;
			cache_block->block->runtime_linked = false;
		}
		cache_block->block->cache_block_index = NONE;
	}
	record_pool_release(g_geometry_cache_entries, block_index);
}

bool g_geometry_cache_recovery_enabled = true;

/* Tries to recover from a failed reservation for required geometry in an offline campaign.
   Recovery empties the cache and starts a three-frame wait. During those frames the cache
   treats requests for required reads as urgent. It waits only for reads requested on the last frame.
   Cutscenes, active waits and a 60-second cooldown prevent recovery.
   When enabled, this call clears the failure flag even if it skips recovery. */
// @retail 0x12e480
void geometry_cache_recover_from_failed_loads(void)
{
	if (g_geometry_cache_recovery_enabled && g_geometry_cache_load_failed)
	{
		if (g_geometry_cache_wait_frame_count <= 0 && (!g_cutscene_globals || !g_cutscene_globals->is_playing) &&
			game_loop_running() && g_current_game->game_mode == _game_mode_campaign_level && !game_simulation_uses_network())
		{
			dword current_time_ms = GetTickCount();

			if (!g_geometry_cache_last_recovery_time ||
				current_time_ms - g_geometry_cache_last_recovery_time >= k_geometry_cache_recovery_cooldown_ms)
			{
				long page_count = g_geometry_cache_physical_memory->page_count;

				// Recovery requires less than 85% of pages in use. Blocks last used at most
				// 5 frames ago count, as do busy blocks of any age. An unfinished read keeps a block busy.
				if ((real)physical_memory_used_pages(g_geometry_cache_physical_memory,
					k_geometry_cache_normal_protected_frames) /
					(real)page_count < k_geometry_cache_recovery_used_fraction)
				{
					// Clearing the HUD message queues leaves prompts and event lines alone.
					// The alert goes to the first local player, if any, and only for nonempty text.
					if (g_current_game->game_mode == _game_mode_campaign_level)
					{
						hud_messages_clear_all();
						main_print_message(local_player_first_index(), _hud_string_bsp_switch_or_cache_recovery);
					}
					geometry_cache_free_all_blocks();
					g_geometry_cache_wait_mode = _cache_wait_for_everything;
					g_geometry_cache_wait_frame_count = k_geometry_cache_recovery_wait_frames;
					g_geometry_cache_last_recovery_time = current_time_ms;
				}
			}
		}
		g_geometry_cache_load_failed = false;
	}
}

/* Updates the geometry cache for one frame. Advances the cache clock and resets allocation
   limits, then tries predicted reads and recovery from failed loads. */
// @retail 0x12dd80
void geometry_cache_update(void)
{
	s_page_cache_allocator *physical = g_geometry_cache_physical_memory;

	if (physical)
	{
		// This inlined version of physical_memory_new_frame resets the limits in a loop.
		if (physical->time == k_page_cache_maximum_time)
		{
			physical_memory_reset_time(physical);
		}
		else
		{
			physical->time++;
		}
		for (short limit_index = 0; limit_index < (long)NUMBEROF(physical->limits); limit_index++)
		{
			physical->limits[limit_index] = k_page_cache_unbounded_limit;
		}
		geometry_cache_load_predicted_blocks();
		geometry_cache_recover_from_failed_loads();
	}
}
