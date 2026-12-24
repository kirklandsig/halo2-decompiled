// @flags /O2 /arch:SSE /Gr
/* HAVOK_MEMORY_POOLS.CPP: the memory Havok allocates from. One block of virtual
   memory (g_havok_memory_block) holds the allocators, built in place: a fixed buffer, a
   Havok pool, and two fixed buffers made when the pool runs short, one in
   the ai's scratch buffers (g_havok_scratch_pool) and one in physical memory
   (g_havok_physical_pool). The game's own c_havok_abstract_allocator (vtable 0x45378c, 0x147110 and on)
   allocates from them. */

#include "base_definitions.h"
#include "globals.h"
#include "havok_memory_pools.h"
#include "game_havok_memory.h"
#include "physical_memory.h"
#include "timing_counters_and_fixups.h"
/* retail has the texture cache's update in place in havok_physical_pool_get's retry loop */
#include "texture_cache_update.h"
#define PHYSICAL_MEMORY_UPDATE texture_cache_update_inlined
#include "texture_cache_allocation_retry.h"
#include <xtl.h>
#include <new.h>

/* the texture cache's physical memory (texture_cache_bitmaps.cpp) */
extern s_physical_object *g_texture_cache_physical_memory;

long __stdcall texture_cache_borrow_memory(long a, long b, long c, long d);
void texture_cache_update_frame(void);
void texture_cache_take_back_block(long a);
double timing_ticks_to_seconds(__int64 ticks);

/* the havok system (havok_world.cpp and later) */
void havok_stop_structure_simulation(void);
void havok_start_structure_simulation(void);
void __stdcall havok_report_statistics(long unknown);
bool havok_evict_object(long attempt, bool active, bool any_object, bool even_if_unknown, long excluded_component_index);

/* the block the allocators live in (havok_world.cpp) */
extern void *g_havok_memory_block;

/* the ai's scratch buffers (ai.cpp) */
extern byte *g_visibility_query_buffer;
extern bool g_visibility_query_buffer_borrowed;

/* the fixed buffer in physical memory (havok_overflow_usage.cpp) */
extern c_havok_fixed_memory *g_havok_physical_pool;

#define HAVOK_SCRATCH_MEMORY_SIZE 0x452e8

/* destroys an allocator built in place and clears its pointer */
static inline void havok_allocator_dispose(c_havok_abstract_allocator **allocator)
{
	(*allocator)->~c_havok_abstract_allocator();
	*allocator = NULL;
}

#define MAX(a, b) ((a) > (b) ? (a) : (b))

void havok_scratch_pool_initialize(void);
void havok_memory_rebuild_simulation(void);
void havok_overflow_pools_dispose(void);
long havok_memory_get_pressure(void);

bool g_havok_memory_initialized;
long g_havok_last_rebuild_time = NONE;
long g_havok_borrowed_texture_block;
long g_havok_memory_phase;
c_havok_abstract_allocator *g_havok_startup_pool;
c_havok_abstract_allocator *g_havok_runtime_pool;

// The singleton installs its first stack page before the service walker runs.
c_game_havok_memory::c_game_havok_memory()
{
	havok_allocator_set_stack_buffer(stack_storage, sizeof(stack_storage));
}

c_game_havok_memory g_havok_game_allocator;

/* the reference count of the game's Havok allocator g_havok_game_allocator: its field at +4, after its
   table pointer (verified at g_havok_game_allocator: 0x45378c, then 1), which havok_memory_pools_initialize
   increments at 0x146a97 */
bool g_havok_rebuilding_simulation;
bool g_havok_cleanup_in_progress;

// Matches retail. The start-up allocator's memory lies right behind its header and is built in place there; that is why
// this construction alone keeps the abstract allocator's table store (0x146a49).
// @retail 0x146a20
void havok_memory_pools_initialize(void)
{
	g_havok_last_rebuild_time = NONE;
	g_havok_memory_phase = 1;
	g_havok_memory_initialized = true;
	g_havok_startup_pool = new (g_havok_memory_block) c_havok_fixed_memory(sizeof(s_havok_fixed_storage));
	g_havok_runtime_pool = new ((byte *)g_havok_memory_block + 0x15040) c_havok_page_pool_allocator;
	(*(long *)((byte *)&g_havok_game_allocator + 4))++;
}


// Releases any overflow pools, destroys both main allocators and marks Havok memory inactive.
// @retail 0x146ac0
void havok_memory_pools_dispose(void)
{
	if (g_havok_scratch_pool)
	{
		havok_overflow_pools_dispose();
	}
	if (g_havok_physical_pool)
	{
		havok_allocator_dispose((c_havok_abstract_allocator **)&g_havok_physical_pool);
		texture_cache_take_back_block(g_havok_borrowed_texture_block);
		g_havok_borrowed_texture_block = 0;
	}
	havok_allocator_dispose(&g_havok_startup_pool);
	havok_allocator_dispose(&g_havok_runtime_pool);
	g_havok_memory_phase = 0;
	g_havok_memory_initialized = false;
}


/* a page aligned block of virtual memory: its size and the offset back to
   the allocation sit before it */
static void virtual_memory_allocate_aligned(void **block_out, long size)
{
	void *result = NULL;
	byte *block = (byte *)VirtualAlloc(result, size + 0x1000, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);

	if (!block)
	{
		GetLastError();
	}
	else
	{
		byte *aligned = (byte *)(((dword)block + 0x1000) & ~0xfff);

		((long *)aligned)[-2] = size;
		((long *)aligned)[-1] = aligned - block;
		result = aligned;
	}
	*block_out = result;
}

// Allocates a page-aligned block of virtual memory for the Havok allocators.
// @retail 0x146b30
void havok_memory_allocate_block(void)
{
	virtual_memory_allocate_aligned(&g_havok_memory_block, 0x105470);
}

// Reserves the AI scratch buffer and builds a fixed overflow pool on its aligned portion.
// @retail 0x146b80
void havok_scratch_pool_initialize(void)
{
	byte *buffer = g_visibility_query_buffer;
	long size = HAVOK_SCRATCH_MEMORY_SIZE;

	g_visibility_query_buffer_borrowed = true;
	if ((dword)buffer & 0xf)
	{
		long adjustment = -(long)buffer & 0xf;

		buffer += adjustment;
		size -= adjustment;
	}
	g_havok_scratch_pool = new ((byte *)g_havok_memory_block + 0x105410) c_havok_fixed_memory(buffer, size);
}

// Matches only while havok_evict_object keeps retail's link-time convention (AL for the active flag; see the comment
// above it in src/havok_world.cpp).
// @retail 0x146bf0
void havok_memory_relieve_pressure(void)
{
	if (!g_havok_cleanup_in_progress)
	{
		long level = havok_memory_get_pressure();
		long last_time = g_havok_last_rebuild_time;
		long attempt;

		g_havok_cleanup_in_progress = true;
		for (attempt = 0; attempt < 3 && level >= 2; attempt++)
		{
			long count = 0;
			long pass;

			if (level >= 3)
			{
				havok_report_statistics(1);
				last_time = g_havok_last_rebuild_time;
			}
			level = havok_memory_get_pressure();
			for (pass = 0; pass < 3 && level >= 2; pass++)
			{
				bool active = pass == 2;
				bool any_object = pass > 1;
				long tries = 0;

				do
				{
					bool recent = last_time != NONE && g_game_time_globals->game_time - last_time < 10;

					if (!havok_evict_object(attempt, active, any_object, recent, NONE))
					{
						if (!attempt && !recent)
						{
							havok_memory_rebuild_simulation();
							level = havok_memory_get_pressure();
							g_havok_last_rebuild_time = last_time = g_game_time_globals->game_time;
							break;
						}
						last_time = g_havok_last_rebuild_time;
						break;
					}
					level = havok_memory_get_pressure();
					if (level < 2)
					{
						last_time = g_havok_last_rebuild_time;
						break;
					}
					tries++;
					if (++count % 8 == 0)
					{
						havok_memory_rebuild_simulation();
						level = havok_memory_get_pressure();
						g_havok_last_rebuild_time = last_time = g_game_time_globals->game_time;
					}
					else
					{
						last_time = g_havok_last_rebuild_time;
					}
				}
				while (tries <= 50);
			}
		}
		g_havok_cleanup_in_progress = false;
	}
}

// Shuts down and restarts Havok, restoring the scratch pool if needed.
// @retail 0x146da0
void havok_memory_rebuild_simulation(void)
{
	bool scratch = g_havok_scratch_pool != NULL;

	havok_stop_structure_simulation();
	g_havok_rebuilding_simulation = true;
	havok_start_structure_simulation();
	g_havok_rebuilding_simulation = false;
	if (scratch && !g_havok_scratch_pool)
	{
		havok_scratch_pool_initialize();
	}
}

// Destroys the overflow allocators and returns the AI scratch buffer and physical memory.
// @retail 0x146de0
void havok_overflow_pools_dispose(void)
{
	if (g_havok_scratch_pool)
	{
		havok_allocator_dispose((c_havok_abstract_allocator **)&g_havok_scratch_pool);
		g_visibility_query_buffer_borrowed = false;
	}
	if (g_havok_physical_pool)
	{
		havok_allocator_dispose((c_havok_abstract_allocator **)&g_havok_physical_pool);
		texture_cache_take_back_block(g_havok_borrowed_texture_block);
		g_havok_borrowed_texture_block = 0;
	}
}

// Returns the physical overflow allocator, trying smaller blocks as needed to create it.
// @retail 0x146e30
c_havok_abstract_allocator *havok_physical_pool_get(void)
{
	if (!g_havok_physical_pool)
	{
		long size = 0x800000;
		byte *block;

		do
		{
			block = (byte *)texture_cache_borrow_with_timeout(size, 0, 0, 0, 90, 1.0f);
			g_havok_borrowed_texture_block = (long)block;
		}
		while (!block && ((size >>= 1) >= 0x100000));

		long padding = (((long)block + 0xf) & ~0xf) - (long)block;
		g_havok_physical_pool = new ((byte *)g_havok_memory_block + 0x105440) c_havok_fixed_memory(block, size - padding);
		havok_report_statistics(1);
	}
	return g_havok_physical_pool;
}

// Rates memory pressure from zero to three using page count, pool usage and overflow allocations.
// @retail 0x146fd0
long havok_memory_get_pressure(void)
{
	long physical_level = 0;
	long pool_level;

	if (g_havok_physical_pool && g_havok_physical_pool->m_count > 0)
	{
		physical_level = 3;
	}
	long scratch_level = 0;
	if (g_havok_scratch_pool && g_havok_scratch_pool->m_count > 0)
	{
		scratch_level = 3;
	}
	if (g_havok_runtime_pool)
	{
		long level;
		c_havok_page_pool_allocator *pool = (c_havok_page_pool_allocator *)g_havok_runtime_pool;

		level = 3;
		if ((real)pool->page_count * (1.0f / 118.0f) < 0.8f)
		{
			real used = pool->get_used_fraction();

			if (used < 0.85f)
			{
				level = 2;
				if (used < 0.75f)
				{
					level = 1;
					if (used < 0.65f)
					{
						level = 0;
					}
				}
			}
		}
		pool_level = level;
	}
	else
	{
		pool_level = 0;
	}
	return MAX(scratch_level, MAX(pool_level, physical_level));
}
