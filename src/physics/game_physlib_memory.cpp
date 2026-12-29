// @flags /O2 /arch:SSE /Gr
/* The game's allocator for the physics library. The startup phase uses only the startup pool.
   Other phases try three pools in turn: the runtime pool (the main one), the scratch pool (the AI
   visibility buffer) and the physical pool (memory borrowed from the texture cache).
   physlib_memory_pools.cpp sets up these pools. Memory is given back to the pool that its address lies in. */

#include "base_definitions.h"
#include "game_physlib_memory.h"
#include "layout_checks.h"
#include "value_limits.h"

// Where the memory of the runtime and startup pools starts and ends, in bytes from the start of each allocator.
// The deallocation methods compare an address with these limits to find its pool.
// The runtime allocator starts its pages k_pool_pages_start_offset bytes into its page array.
// The startup buffer follows the fixed allocator in the same allocation.
enum
{
	k_runtime_pool_start = offsetof(c_physlib_page_pool_allocator, pages) + k_pool_pages_start_offset,
	k_runtime_pool_end = offsetof(c_physlib_page_pool_allocator, page_count),
	k_startup_pool_start = sizeof(c_physlib_fixed_memory_base),
	k_startup_pool_end = k_startup_pool_start + sizeof(s_physlib_fixed_storage)
};

CHECK_LAYOUT(k_runtime_pool_start == 0x4340 && k_runtime_pool_end == 0xf0340);
CHECK_LAYOUT(k_startup_pool_start == 0x30 && k_startup_pool_end == 0x15030);

// The address test includes both endpoints, even the address just past the storage.
#define ADDRESS_IN_BLOCK(address, start, end) (PIN((long)(address), (long)(start), (long)(end)) == (long)(address))

// The compiler writes this function itself: it destroys the allocator and can free its memory.
// @retail 0x1470f0 deleting c_game_physlib_memory

// Allocates memory for the physics library from the startup pool alone during startup, otherwise from the runtime,
// scratch and physical pools in that order. All three allocation methods follow this order.
// @retail 0x147110
void *c_game_physlib_memory::allocate(long size, long memory_class)
{
	void *result;

	switch (g_physlib_memory_phase)
	{
	case _physlib_memory_phase_startup:
		return g_physlib_startup_pool->allocate(size, memory_class);
	}
	result = g_physlib_runtime_pool->allocate(size, memory_class);
	if (!result)
	{
		result = g_physlib_scratch_pool->allocate(size, memory_class);
		if (!result)
		{
			result = physlib_physical_pool_get()->allocate(size, memory_class);
		}
	}
	return result;
}

// Frees the allocation at address and ignores a null address.
// All three deallocation methods choose the pool by address regardless of g_physlib_memory_phase.
// Any non-null address outside the first three pools goes to the physical pool.
// @retail 0x147160
void c_game_physlib_memory::deallocate(void *address)
{
	if (address)
	{
		if (ADDRESS_IN_BLOCK(address, (byte *)g_physlib_runtime_pool + (long)k_runtime_pool_start,
			(byte *)g_physlib_runtime_pool + (long)k_runtime_pool_end))
		{
			g_physlib_runtime_pool->deallocate(address);
		}
		else if (ADDRESS_IN_BLOCK(address, (byte *)g_physlib_startup_pool + (long)k_startup_pool_start,
			(byte *)g_physlib_startup_pool + (long)k_startup_pool_end))
		{
			g_physlib_startup_pool->deallocate(address);
		}
		else if (ADDRESS_IN_BLOCK(address, g_physlib_scratch_pool->m_buffer,
			(byte *)g_physlib_scratch_pool->m_buffer + g_physlib_scratch_pool->m_size))
		{
			g_physlib_scratch_pool->deallocate(address);
		}
		else
		{
			physlib_physical_pool_get()->deallocate(address);
		}
	}
}

// Allocates memory with an alignment in bytes. The fixed pools support alignments of 1, 2, 4, 8 or 16.
// @retail 0x1471e0
void *c_game_physlib_memory::allocate_aligned(long alignment, long size, long memory_class)
{
	void *result;

	switch (g_physlib_memory_phase)
	{
	case _physlib_memory_phase_startup:
		return g_physlib_startup_pool->allocate_aligned(alignment, size, memory_class);
	}
	result = g_physlib_runtime_pool->allocate_aligned(alignment, size, memory_class);
	if (!result)
	{
		result = g_physlib_scratch_pool->allocate_aligned(alignment, size, memory_class);
		if (!result)
		{
			result = physlib_physical_pool_get()->allocate_aligned(alignment, size, memory_class);
		}
	}
	return result;
}

// Frees an allocation of allocate_aligned and ignores a null address.
// @retail 0x147240
void c_game_physlib_memory::deallocate_aligned(void *address)
{
	if (address)
	{
		if (ADDRESS_IN_BLOCK(address, (byte *)g_physlib_runtime_pool + (long)k_runtime_pool_start,
			(byte *)g_physlib_runtime_pool + (long)k_runtime_pool_end))
		{
			g_physlib_runtime_pool->deallocate_aligned(address);
		}
		else if (ADDRESS_IN_BLOCK(address, (byte *)g_physlib_startup_pool + (long)k_startup_pool_start,
			(byte *)g_physlib_startup_pool + (long)k_startup_pool_end))
		{
			g_physlib_startup_pool->deallocate_aligned(address);
		}
		else if (ADDRESS_IN_BLOCK(address, g_physlib_scratch_pool->m_buffer,
			(byte *)g_physlib_scratch_pool->m_buffer + g_physlib_scratch_pool->m_size))
		{
			g_physlib_scratch_pool->deallocate_aligned(address);
		}
		else
		{
			physlib_physical_pool_get()->deallocate_aligned(address);
		}
	}
}

// Allocates a raw block, which release_block frees with its original size and memory class.
// @retail 0x1472c0
void *c_game_physlib_memory::allocate_block(long size, long memory_class)
{
	void *result;

	switch (g_physlib_memory_phase)
	{
	case _physlib_memory_phase_startup:
		return g_physlib_startup_pool->allocate_block(size, memory_class);
	}
	result = g_physlib_runtime_pool->allocate_block(size, memory_class);
	if (!result)
	{
		result = g_physlib_scratch_pool->allocate_block(size, memory_class);
		if (!result)
		{
			result = physlib_physical_pool_get()->allocate_block(size, memory_class);
		}
	}
	return result;
}

// Frees a block of allocate_block, given its original size and memory class. Ignores a null address.
// @retail 0x147320
void c_game_physlib_memory::release_block(void *address, long size, long memory_class)
{
	if (address)
	{
		if (ADDRESS_IN_BLOCK(address, (byte *)g_physlib_runtime_pool + (long)k_runtime_pool_start,
			(byte *)g_physlib_runtime_pool + (long)k_runtime_pool_end))
		{
			g_physlib_runtime_pool->release_block(address, size, memory_class);
		}
		else if (ADDRESS_IN_BLOCK(address, (byte *)g_physlib_startup_pool + (long)k_startup_pool_start,
			(byte *)g_physlib_startup_pool + (long)k_startup_pool_end))
		{
			g_physlib_startup_pool->release_block(address, size, memory_class);
		}
		else if (ADDRESS_IN_BLOCK(address, g_physlib_scratch_pool->m_buffer,
			(byte *)g_physlib_scratch_pool->m_buffer + g_physlib_scratch_pool->m_size))
		{
			g_physlib_scratch_pool->release_block(address, size, memory_class);
		}
		else
		{
			physlib_physical_pool_get()->release_block(address, size, memory_class);
		}
	}
}

// Returns the one allocator of the game, for physlib_startup.cpp to install.
// @retail 0x1473b0
c_physlib_abstract_allocator *physlib_get_game_allocator(void)
{
	return &g_physlib_game_allocator;
}
