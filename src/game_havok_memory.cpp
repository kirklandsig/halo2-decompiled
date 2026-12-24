// @flags /O2 /arch:SSE /Gr
/* GAME_HAVOK_MEMORY.CPP: the game's c_havok_abstract_allocator (vtable 0x45378c), which Havok
   allocates through: it takes memory from the fixed buffer while only that
   exists (g_479890 is 1), otherwise from the pool, then the ai's scratch
   buffers, then the buffer in physical memory, and frees an address to the
   allocator whose memory holds it (see havok_memory_pools.cpp) */

#include "base_definitions.h"
#include "game_havok_memory.h"

extern long g_479890;
extern c_havok_abstract_allocator *g_479894;
extern c_havok_abstract_allocator *g_479898;
extern c_havok_fixed_memory *g_47989c;

c_havok_abstract_allocator *havok_physical_pool_get(void);

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* whether the address lies in the block: pinning it to the block's bounds leaves it unchanged */
#define ADDRESS_IN_BLOCK(address, start, end) (PIN((long)(address), (long)(start), (long)(end)) == (long)(address))

// @retail 0x1470f0 deleting c_game_havok_memory

// @retail 0x147110
void *c_game_havok_memory::allocate(long size, long memory_class)
{
	void *result;

	switch (g_479890)
	{
	case 1:
		return g_479894->allocate(size, memory_class);
	}
	result = g_479898->allocate(size, memory_class);
	if (!result)
	{
		result = g_47989c->allocate(size, memory_class);
		if (!result)
		{
			result = havok_physical_pool_get()->allocate(size, memory_class);
		}
	}
	return result;
}

// @retail 0x147160
void c_game_havok_memory::deallocate(void *address)
{
	if (address)
	{
		if (ADDRESS_IN_BLOCK(address, (byte *)g_479898 + 0x4340, (byte *)g_479898 + 0xf0340))
		{
			g_479898->deallocate(address);
		}
		else if (ADDRESS_IN_BLOCK(address, (byte *)g_479894 + 0x30, (byte *)g_479894 + 0x15030))
		{
			g_479894->deallocate(address);
		}
		else if (ADDRESS_IN_BLOCK(address, g_47989c->m_buffer, (byte *)g_47989c->m_buffer + g_47989c->m_size))
		{
			g_47989c->deallocate(address);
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

	switch (g_479890)
	{
	case 1:
		return g_479894->allocate_aligned(alignment, size, memory_class);
	}
	result = g_479898->allocate_aligned(alignment, size, memory_class);
	if (!result)
	{
		result = g_47989c->allocate_aligned(alignment, size, memory_class);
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
		if (ADDRESS_IN_BLOCK(address, (byte *)g_479898 + 0x4340, (byte *)g_479898 + 0xf0340))
		{
			g_479898->deallocate_aligned(address);
		}
		else if (ADDRESS_IN_BLOCK(address, (byte *)g_479894 + 0x30, (byte *)g_479894 + 0x15030))
		{
			g_479894->deallocate_aligned(address);
		}
		else if (ADDRESS_IN_BLOCK(address, g_47989c->m_buffer, (byte *)g_47989c->m_buffer + g_47989c->m_size))
		{
			g_47989c->deallocate_aligned(address);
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

	switch (g_479890)
	{
	case 1:
		return g_479894->allocate16(size, memory_class);
	}
	result = g_479898->allocate16(size, memory_class);
	if (!result)
	{
		result = g_47989c->allocate16(size, memory_class);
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
		if (ADDRESS_IN_BLOCK(address, (byte *)g_479898 + 0x4340, (byte *)g_479898 + 0xf0340))
		{
			g_479898->deallocate16(address, size, memory_class);
		}
		else if (ADDRESS_IN_BLOCK(address, (byte *)g_479894 + 0x30, (byte *)g_479894 + 0x15030))
		{
			g_479894->deallocate16(address, size, memory_class);
		}
		else if (ADDRESS_IN_BLOCK(address, g_47989c->m_buffer, (byte *)g_47989c->m_buffer + g_47989c->m_size))
		{
			g_47989c->deallocate16(address, size, memory_class);
		}
		else
		{
			havok_physical_pool_get()->deallocate16(address, size, memory_class);
		}
	}
}

// Returns the shared game allocator that Havok uses for memory requests.
// @retail 0x1473b0
c_havok_abstract_allocator *havok_get_game_allocator(void)
{
	return &g_4798b0;
}
