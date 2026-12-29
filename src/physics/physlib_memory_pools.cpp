// @flags /O2 /arch:SSE /Gr
/* The physics library builds its startup and runtime allocators in one block of virtual memory.
   physlib_memory_pools_initialize shows how they share it. The scratch pool reserves the visibility query
   buffer in advance. AI searches borrow it too, so the comments here call it the AI scratch buffer.
   When the runtime pool cannot fill a request, the physics library tries the scratch pool first, then the physical
   pool. The physical pool borrows memory from the texture cache on first use. physlib_memory_get_pressure rates how
   short memory is. Under high pressure physlib_memory_relieve_pressure removes objects from the simulation or rebuilds
   it. physlib_get_memory_allocator at the end returns the allocator that all code of the physics library uses. */

#include "base_definitions.h"
#include "globals.h"
#include "physlib_memory_pools.h"
#include "game_physlib_memory.h"
#include "physical_memory.h"
#include "timing_counters.h"
#include "texture_cache_bitmaps.h"
#include "xbox_texture_cache_update.h"
#include "physlib_bsp_lifecycle.h"
#include "game_physlib_world.h"
#include "ai.h"
#include "physlib_overflow_usage.h"

/* physlib_physical_pool_get updates the cache inline after each of the first 90 failures at each size. */
#include "texture_cache_update.h"
#define TEXTURE_CACHE_RETRY_UPDATE texture_cache_update_inlined
#include "texture_cache_allocation_retry.h"
#include "value_limits.h"
#include <xtl.h>
#include <new.h>

// The whole visibility query buffer: two s_visible_cluster_collection records of 0x22974 bytes.
#define PHYSLIB_SCRATCH_MEMORY_SIZE 0x452e8

enum e_physlib_memory_pressure
{
	_physlib_memory_pressure_none = 0,
	_physlib_memory_pressure_low = 1,
	_physlib_memory_pressure_high = 2,
	_physlib_memory_pressure_critical = 3
};

enum
{
	k_physlib_memory_block_size = 0x105470,
	k_eviction_attempt_count = 3,
	k_eviction_pass_count = 3,
	k_last_eviction_retry = 50,
	_eviction_pass_active_islands = 2,
	k_rebuild_cooldown_ticks = 10,
	k_physical_pool_initial_size = 0x800000,
	k_physical_pool_minimum_size = 0x100000
};

/* Offsets within g_physlib_memory_block: startup pool at 0, runtime pool at 0x15040,
   followed by the scratch and physical fixed-pool headers. */
#define k_physlib_runtime_pool_offset 0x15040
#define k_physlib_scratch_pool_offset 0x105410
#define k_physlib_physical_pool_offset 0x105440
#define k_virtual_memory_page_size 0x1000
#define k_virtual_memory_page_alignment_mask 0xfff
#define k_physlib_pool_alignment_mask 0xf
#define k_evictions_per_rebuild 8
#define k_runtime_pool_page_limit 118.0f

// Pages count as soon as the allocator takes them. Block usage counts only bytes in live blocks.
#define k_runtime_pool_critical_page_fraction 0.8f
#define k_runtime_pool_critical_block_fraction 0.85f
#define k_runtime_pool_high_block_fraction 0.75f
#define k_runtime_pool_low_block_fraction 0.65f

/* Destroy the allocator and clear its pointer. The allocator shares its storage with the other pools,
   so only its destructor runs here. The fixed pools pass their pointer slots through the common
   allocator interface so disposal also clears the original pointers. */
static inline void physlib_allocator_dispose(c_physlib_abstract_allocator **allocator)
{
	(*allocator)->~c_physlib_abstract_allocator();
	*allocator = NULL;
}

void physlib_memory_rebuild_simulation(void);
long physlib_memory_get_pressure(void);

bool g_physlib_memory_initialized;
long g_physlib_last_rebuild_time = NONE;
long g_physlib_borrowed_texture_block;
long g_physlib_memory_phase;
c_physlib_abstract_allocator *g_physlib_startup_pool;
c_physlib_abstract_allocator *g_physlib_runtime_pool;

// The game allocator sets up its first scratch stack page before the physics library creates the registered services.
c_game_physlib_memory::c_game_physlib_memory()
{
	physlib_allocator_set_stack_buffer(stack_storage, sizeof(stack_storage));
}

c_game_physlib_memory g_physlib_game_allocator;
bool g_physlib_rebuilding_simulation;
bool g_physlib_cleanup_in_progress;

// Builds the startup and runtime allocators in the shared block and selects the startup phase.
// The startup buffer begins immediately after its allocator in the shared block.
// Only this construction writes the abstract allocator's virtual table pointer, as in the original.
// @retail 0x146a20
void physlib_memory_pools_initialize(void)
{
	g_physlib_last_rebuild_time = NONE;
	g_physlib_memory_phase = _physlib_memory_phase_startup;
	g_physlib_memory_initialized = true;
	g_physlib_startup_pool = new (g_physlib_memory_block) c_physlib_fixed_memory(sizeof(s_physlib_fixed_storage));
	g_physlib_runtime_pool =
		new ((byte *)g_physlib_memory_block + k_physlib_runtime_pool_offset) c_physlib_page_pool_allocator;
	// Keep an extra reference on the game allocator so shutdown does not delete it.
	g_physlib_game_allocator.reference_count++;
}

// Releases any overflow pools, destroys both main allocators and marks the physics library's memory inactive.
// @retail 0x146ac0
void physlib_memory_pools_dispose(void)
{
	if (g_physlib_scratch_pool)
	{
		physlib_overflow_pools_dispose();
	}
	if (g_physlib_physical_pool)
	{
		physlib_allocator_dispose((c_physlib_abstract_allocator **)&g_physlib_physical_pool);
		texture_cache_take_back_block(g_physlib_borrowed_texture_block);
		g_physlib_borrowed_texture_block = 0;
	}
	physlib_allocator_dispose(&g_physlib_startup_pool);
	physlib_allocator_dispose(&g_physlib_runtime_pool);
	g_physlib_memory_phase = _physlib_memory_phase_inactive;
	g_physlib_memory_initialized = false;
}

/* Allocate a page-aligned block of virtual memory and write its address to block_out.
   Write null on failure. The two words before the aligned block hold its requested size
   and the distance in bytes back to the original allocation. */
static void virtual_memory_allocate_aligned(void **block_out, long size)
{
	void *result = NULL;
	byte *block = (byte *)VirtualAlloc(result, size + k_virtual_memory_page_size, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);

	if (!block)
	{
		GetLastError();
	}
	else
	{
		byte *aligned = (byte *)(((dword)block + k_virtual_memory_page_size) & ~k_virtual_memory_page_alignment_mask);

		((long *)aligned)[-2] = size;
		((long *)aligned)[-1] = aligned - block;
		result = aligned;
	}
	*block_out = result;
}

// Allocates a page-aligned block of virtual memory for the physics library's allocators.
// @retail 0x146b30
void physlib_memory_allocate_block(void)
{
	virtual_memory_allocate_aligned(&g_physlib_memory_block, k_physlib_memory_block_size);
}

// Reserves the AI scratch buffer and builds a fixed overflow pool on its aligned portion.
// @retail 0x146b80
void physlib_scratch_pool_initialize(void)
{
	byte *buffer = g_visibility_query_buffer;
	long size = PHYSLIB_SCRATCH_MEMORY_SIZE;

	g_visibility_query_buffer_borrowed = true;
	if ((dword)buffer & k_physlib_pool_alignment_mask)
	{
		long adjustment = -(long)buffer & k_physlib_pool_alignment_mask;

		buffer += adjustment;
		size -= adjustment;
	}
	g_physlib_scratch_pool = new ((byte *)g_physlib_memory_block + k_physlib_scratch_pool_offset) c_physlib_fixed_memory(buffer, size);
}

// Relieves high memory pressure by evicting objects and rebuilding the simulation as needed.
// Each attempt allows more kinds of object: first those on the garbage list, then crates too, then also
// bipeds and vehicles with no controlling player.
// Each attempt searches fixed and inactive islands before active ones. An island is a group of bodies that
// are simulated together. Client copies become fixed instead of being removed.
// @retail 0x146bf0
void physlib_memory_relieve_pressure(void)
{
	if (!g_physlib_cleanup_in_progress)
	{
		long level = physlib_memory_get_pressure();
		long last_rebuild_tick = g_physlib_last_rebuild_time;
		long attempt;

		g_physlib_cleanup_in_progress = true;
		for (attempt = 0; attempt < k_eviction_attempt_count && level >= _physlib_memory_pressure_high; attempt++)
		{
			long eviction_count = 0;
			long pass;

			if (level >= _physlib_memory_pressure_critical)
			{
				// The report ignores its flags argument.
				physlib_report_statistics(1);
				last_rebuild_tick = g_physlib_last_rebuild_time;
			}
			level = physlib_memory_get_pressure();
			for (pass = 0; pass < k_eviction_pass_count && level >= _physlib_memory_pressure_high; pass++)
			{
				bool search_active_islands = pass == _eviction_pass_active_islands;
				// The first two passes make the same search.
				// The final pass also admits objects whose header active flag is clear.
				bool include_inactive_objects = pass > 1;
				long tries = 0;

				do
				{
					bool rebuilt_recently = last_rebuild_tick != NONE && g_game_time_globals->game_time - last_rebuild_tick < k_rebuild_cooldown_ticks;

					// During the cooldown, client copies are eligible for eviction too.
					if (!physlib_evict_object(attempt, search_active_islands, include_inactive_objects, rebuilt_recently, NONE))
					{
						if (!attempt && !rebuilt_recently)
						{
							physlib_memory_rebuild_simulation();
							level = physlib_memory_get_pressure();
							g_physlib_last_rebuild_time = last_rebuild_tick = g_game_time_globals->game_time;
							break;
						}
						last_rebuild_tick = g_physlib_last_rebuild_time;
						break;
					}
					level = physlib_memory_get_pressure();
					if (level < _physlib_memory_pressure_high)
					{
						last_rebuild_tick = g_physlib_last_rebuild_time;
						break;
					}
					tries++;
					// Every eighth eviction across the passes forces a rebuild if pressure is still high.
					// This rebuild ignores the cooldown.
					if (++eviction_count % k_evictions_per_rebuild == 0)
					{
						physlib_memory_rebuild_simulation();
						level = physlib_memory_get_pressure();
						g_physlib_last_rebuild_time = last_rebuild_tick = g_game_time_globals->game_time;
					}
					else
					{
						last_rebuild_tick = g_physlib_last_rebuild_time;
					}
				}
				// The inclusive test allows up to 51 evictions per pass.
				while (tries <= k_last_eviction_retry);
			}
		}
		g_physlib_cleanup_in_progress = false;
	}
}

// Shuts down and restarts the physics library, restoring the scratch pool if needed.
// @retail 0x146da0
void physlib_memory_rebuild_simulation(void)
{
	bool scratch = g_physlib_scratch_pool != NULL;

	physlib_stop_structure_simulation();
	g_physlib_rebuilding_simulation = true;
	physlib_start_structure_simulation();
	g_physlib_rebuilding_simulation = false;
	if (scratch && !g_physlib_scratch_pool)
	{
		physlib_scratch_pool_initialize();
	}
}

// Destroys the overflow allocators and returns the AI scratch buffer and physical memory.
// @retail 0x146de0
void physlib_overflow_pools_dispose(void)
{
	if (g_physlib_scratch_pool)
	{
		physlib_allocator_dispose((c_physlib_abstract_allocator **)&g_physlib_scratch_pool);
		g_visibility_query_buffer_borrowed = false;
	}
	if (g_physlib_physical_pool)
	{
		physlib_allocator_dispose((c_physlib_abstract_allocator **)&g_physlib_physical_pool);
		texture_cache_take_back_block(g_physlib_borrowed_texture_block);
		g_physlib_borrowed_texture_block = 0;
	}
}

// Return the physical overflow pool, creating it if needed.
// To create it, request 8 MiB from the texture cache and halve the request on failure down to 1 MiB.
// If every request fails, the loop still leaves a size of 512 KiB and the pool gets a null buffer.
// @retail 0x146e30
c_physlib_abstract_allocator *physlib_physical_pool_get(void)
{
	if (!g_physlib_physical_pool)
	{
		long size = k_physical_pool_initial_size;
		byte *block;

		do
		{
			block = (byte *)texture_cache_borrow_with_timeout(size, 0, 0, 0, k_texture_cache_borrow_maximum_updates,
				k_texture_cache_borrow_timeout_seconds);
			g_physlib_borrowed_texture_block = (long)block;
		}
		while (!block && ((size >>= 1) >= k_physical_pool_minimum_size));

		// The padding only shortens the pool. Its start stays at the block itself, as in the original.
		long padding = (((long)block + k_physlib_pool_alignment_mask) & ~k_physlib_pool_alignment_mask) - (long)block;
		g_physlib_physical_pool = new ((byte *)g_physlib_memory_block + k_physlib_physical_pool_offset)
			c_physlib_fixed_memory(block, size - padding);
		// The report ignores its flags argument.
		physlib_report_statistics(1);
	}
	return g_physlib_physical_pool;
}

// Rates memory pressure from runtime page count, pool usage and overflow allocations.
// Any live overflow allocation makes pressure critical. Below the critical page and byte limits,
// runtime pool usage determines the level.
// @retail 0x146fd0
long physlib_memory_get_pressure(void)
{
	long physical_level = _physlib_memory_pressure_none;
	long pool_level;

	if (g_physlib_physical_pool && g_physlib_physical_pool->m_count > 0)
	{
		physical_level = _physlib_memory_pressure_critical;
	}
	long scratch_level = _physlib_memory_pressure_none;
	if (g_physlib_scratch_pool && g_physlib_scratch_pool->m_count > 0)
	{
		scratch_level = _physlib_memory_pressure_critical;
	}
	if (g_physlib_runtime_pool)
	{
		long level;
		// Only the runtime allocator has pages and size classes.
		c_physlib_page_pool_allocator *pool = (c_physlib_page_pool_allocator *)g_physlib_runtime_pool;

		level = _physlib_memory_pressure_critical;
		if ((real)pool->page_count * (1.0f / k_runtime_pool_page_limit) < k_runtime_pool_critical_page_fraction)
		{
			real used = pool->get_used_fraction();

			if (used < k_runtime_pool_critical_block_fraction)
			{
				level = _physlib_memory_pressure_high;
				if (used < k_runtime_pool_high_block_fraction)
				{
					level = _physlib_memory_pressure_low;
					if (used < k_runtime_pool_low_block_fraction)
					{
						level = _physlib_memory_pressure_none;
					}
				}
			}
		}
		pool_level = level;
	}
	else
	{
		pool_level = _physlib_memory_pressure_none;
	}
	return MAX(scratch_level, MAX(pool_level, physical_level));
}

// Returns the allocator that physlib_set_memory_allocator installed for all blocks of the physics library.
// The type declares only release_block with its arguments, so a caller casts it to reach the rest.
// @retail 0x46220
c_physlib_block_release_view *physlib_get_memory_allocator(void)
{
	return g_physlib_memory_allocator;
}
