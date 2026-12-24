// @flags /O2 /arch:SSE /Gr
/* The game's allocator for the physics library, Havok. Phase 1 uses only the start-up buffer.
   In other phases it tries the main pool, the AI visibility buffer and then physical memory borrowed
   from the texture cache. havok_memory_pools.cpp sets up these pools. */

#include "base_definitions.h"
#include "game_havok_memory.h"

extern long g_havok_memory_phase;
extern c_havok_abstract_allocator *g_havok_startup_pool;
extern c_havok_abstract_allocator *g_havok_runtime_pool;
extern c_havok_fixed_memory *g_havok_scratch_pool;

c_havok_abstract_allocator *havok_physical_pool_get(void);

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* Whether the address lies in the block, its end included: pinning it to the bounds leaves it unchanged.
   The memory of the main pool starts 0x4340 bytes behind the pool and ends at 0xf0340; that of the start-up
   buffer goes from 0x30 to 0x15030. */
#define ADDRESS_IN_BLOCK(address, start, end) (PIN((long)(address), (long)(start), (long)(end)) == (long)(address))

// @retail 0x1470f0 deleting c_game_havok_memory

// The three allocation methods use the same pool order. In phase 1 a failed request returns
// immediately, even if another pool has space.
// @retail 0x147110
void *c_game_havok_memory::allocate(long size, long memory_class)
{
	void *result;

	switch (g_havok_memory_phase)
	{
	case 1:
		return g_havok_startup_pool->allocate(size, memory_class);
	}
	result = g_havok_runtime_pool->allocate(size, memory_class);
	if (!result)
	{
		result = g_havok_scratch_pool->allocate(size, memory_class);
		if (!result)
		{
			result = havok_physical_pool_get()->allocate(size, memory_class);
		}
	}
	return result;
}

// All three deallocation methods choose the pool by address regardless of g_havok_memory_phase.
// Any non-null address outside the first three pools goes to the physical pool.
// @retail 0x147160
void c_game_havok_memory::deallocate(void *address)
{
	if (address)
	{
		if (ADDRESS_IN_BLOCK(address, (byte *)g_havok_runtime_pool + 0x4340, (byte *)g_havok_runtime_pool + 0xf0340))
		{
			g_havok_runtime_pool->deallocate(address);
		}
		else if (ADDRESS_IN_BLOCK(address, (byte *)g_havok_startup_pool + 0x30, (byte *)g_havok_startup_pool + 0x15030))
		{
			g_havok_startup_pool->deallocate(address);
		}
		else if (ADDRESS_IN_BLOCK(address, g_havok_scratch_pool->m_buffer, (byte *)g_havok_scratch_pool->m_buffer + g_havok_scratch_pool->m_size))
		{
			g_havok_scratch_pool->deallocate(address);
		}
		else
		{
			havok_physical_pool_get()->deallocate(address);
		}
	}
}

// @retail 0x1471e0
void *c_game_havok_memory::allocate_aligned(long alignment, long size, long memory_class)
{
	void *result;

	switch (g_havok_memory_phase)
	{
	case 1:
		return g_havok_startup_pool->allocate_aligned(alignment, size, memory_class);
	}
	result = g_havok_runtime_pool->allocate_aligned(alignment, size, memory_class);
	if (!result)
	{
		result = g_havok_scratch_pool->allocate_aligned(alignment, size, memory_class);
		if (!result)
		{
			result = havok_physical_pool_get()->allocate_aligned(alignment, size, memory_class);
		}
	}
	return result;
}

// @retail 0x147240
void c_game_havok_memory::deallocate_aligned(void *address)
{
	if (address)
	{
		if (ADDRESS_IN_BLOCK(address, (byte *)g_havok_runtime_pool + 0x4340, (byte *)g_havok_runtime_pool + 0xf0340))
		{
			g_havok_runtime_pool->deallocate_aligned(address);
		}
		else if (ADDRESS_IN_BLOCK(address, (byte *)g_havok_startup_pool + 0x30, (byte *)g_havok_startup_pool + 0x15030))
		{
			g_havok_startup_pool->deallocate_aligned(address);
		}
		else if (ADDRESS_IN_BLOCK(address, g_havok_scratch_pool->m_buffer, (byte *)g_havok_scratch_pool->m_buffer + g_havok_scratch_pool->m_size))
		{
			g_havok_scratch_pool->deallocate_aligned(address);
		}
		else
		{
			havok_physical_pool_get()->deallocate_aligned(address);
		}
	}
}

// @retail 0x1472c0
void *c_game_havok_memory::allocate16(long size, long memory_class)
{
	void *result;

	switch (g_havok_memory_phase)
	{
	case 1:
		return g_havok_startup_pool->allocate16(size, memory_class);
	}
	result = g_havok_runtime_pool->allocate16(size, memory_class);
	if (!result)
	{
		result = g_havok_scratch_pool->allocate16(size, memory_class);
		if (!result)
		{
			result = havok_physical_pool_get()->allocate16(size, memory_class);
		}
	}
	return result;
}

// @retail 0x147320
void c_game_havok_memory::deallocate16(void *address, long size, long memory_class)
{
	if (address)
	{
		if (ADDRESS_IN_BLOCK(address, (byte *)g_havok_runtime_pool + 0x4340, (byte *)g_havok_runtime_pool + 0xf0340))
		{
			g_havok_runtime_pool->deallocate16(address, size, memory_class);
		}
		else if (ADDRESS_IN_BLOCK(address, (byte *)g_havok_startup_pool + 0x30, (byte *)g_havok_startup_pool + 0x15030))
		{
			g_havok_startup_pool->deallocate16(address, size, memory_class);
		}
		else if (ADDRESS_IN_BLOCK(address, g_havok_scratch_pool->m_buffer, (byte *)g_havok_scratch_pool->m_buffer + g_havok_scratch_pool->m_size))
		{
			g_havok_scratch_pool->deallocate16(address, size, memory_class);
		}
		else
		{
			havok_physical_pool_get()->deallocate16(address, size, memory_class);
		}
	}
}

// Returns the one allocator of the game, for havok_library_startup.cpp to install.
// @retail 0x1473b0
c_havok_abstract_allocator *havok_get_game_allocator(void)
{
	return &g_havok_game_allocator;
}
