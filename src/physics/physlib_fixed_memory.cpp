// @flags /O2 /arch:SSE /Gr
/* An allocator for a buffer of fixed size, and the reports on the three pools that use it: the physical overflow
   pool, the scratch pool and the startup pool. It packs blocks from the start of the buffer and their offset and
   size entries from the end. Counted from the end of the buffer, entry i is at [-1 - i] and the last entry is
   at [-m_count]. All allocations go through allocate_aligned, which looks for a gap between live
   blocks before it takes unused space. The allocator's virtual table is at 0x4576a4. */

#include <string.h>
#include "base_definitions.h"
#include "physlib_memory_pools.h"
#include "physlib_fixed_memory.h"

#define k_physlib_alignment_mask 15

#define k_physlib_block_alignment 16

enum
{
	/* The room of the startup pool in g_physlib_memory_block, up to the runtime pool: the allocator of 0x30 bytes,
	   its buffer of 0x15000 bytes and 16 unused bytes. */
	k_physlib_startup_pool_total_size = 0x15040
};

/* Places a block between offset and limit. Returns its address and fills in the entry if the entire block fits
   before the limit. Otherwise returns null and leaves the entry alone.
   An alignment of 2, 4, 8 or 16 rounds the offset up to a 16-byte boundary. An alignment of 1 leaves it alone. */
// @retail 0x22c330
inline void *c_physlib_fixed_memory::physlib_fixed_memory_place_block(long alignment, long limit,
	long size, s_fixed_memory_entry *entry, long offset)
{
	void *result = NULL;
	if (limit >= offset)
	{
		switch (alignment)
		{
		case 1:
			if (limit >= size + offset)
			{
				entry->offset = offset;
				entry->size = size;
				result = (byte *)m_buffer + offset;
			}
			break;
		case 2:
		case 4:
		case 8:
		case k_physlib_block_alignment:
		{
			long aligned_offset = (offset + k_physlib_alignment_mask) & ~k_physlib_alignment_mask;
			if (limit >= aligned_offset + size)
			{
				entry->offset = aligned_offset;
				entry->size = size;
				result = (byte *)m_buffer + aligned_offset;
			}
			break;
		}
		default:
			__assume(0);
		}
	}
	return result;
}

/* Allocates a block without alignment. */
// @retail 0x22c0a0
void *c_physlib_fixed_memory::allocate(long size, long memory_class)
{
	return allocate_aligned(1, size, memory_class);
}

/* Releases the block at the given address. All release methods call deallocate_aligned,
   which needs only the address. */
// @retail 0x22c0c0
void c_physlib_fixed_memory::deallocate(void *address)
{
	deallocate_aligned(address);
}

/* Releases the block at address. An address without a block is ignored.
   Removing an entry leaves a reusable gap. The other blocks keep their addresses. */
// @retail 0x22c280
void c_physlib_fixed_memory::deallocate_aligned(void *address)
{
	for (long i = 0; i < m_count; i++)
	{
		if ((byte *)m_buffer + ((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - i].offset == address)
		{
			for (long j = i; j < m_count - 1; j++)
			{
				((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - j] =
					((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-2 - j];
			}
			m_count--;
			return;
		}
	}
}

/* Allocates a block on a 16-byte boundary. */
// @retail 0x22c300
void *c_physlib_fixed_memory::allocate_block(long size, long memory_class)
{
	return allocate_aligned(k_physlib_block_alignment, size, memory_class);
}

/* Releases a block from allocate_block. Its size is not needed. */
// @retail 0x22c320
void c_physlib_fixed_memory::release_block(void *address, long size, long memory_class)
{
	deallocate_aligned(address);
}

/* Counts the live blocks of the physical overflow pool and their bytes. Without a pool the report is all zero. */
// @retail 0x22cbd0
void physlib_physical_pool_get_statistics(c_physlib_fixed_memory *memory,
	s_physlib_physical_pool_statistics *statistics)
{
	if (memory)
	{
		statistics->header_size = sizeof(c_physlib_fixed_memory);
		statistics->allocation_count = memory->m_count;
		statistics->allocated_size = 0;
		for (long i = 0; i < memory->m_count; i++)
		{
			s_fixed_memory_entry *entries = (s_fixed_memory_entry *)((byte *)memory->m_buffer + memory->m_size);

			statistics->allocated_size += entries[-1 - i].size;
		}
		statistics->debug_size = 0;
	}
	else
	{
		memset(statistics, 0, sizeof(*statistics));
	}
}

/* Makes the same report for the scratch overflow pool, in the shorter 16-byte record. */
// @retail 0x22cc30
void physlib_scratch_pool_get_statistics(c_physlib_fixed_memory *memory, s_physlib_fixed_pool_statistics *statistics)
{
	if (memory)
	{
		statistics->header_size = sizeof(c_physlib_fixed_memory);
		statistics->allocation_count = memory->m_count;
		statistics->allocated_size = 0;
		for (long i = 0; i < memory->m_count; i++)
		{
			s_fixed_memory_entry *entries = (s_fixed_memory_entry *)((byte *)memory->m_buffer + memory->m_size);

			statistics->allocated_size += entries[-1 - i].size;
		}
		/* The repeated assignment matches the original code. */
		statistics->allocation_count = memory->m_count;
		statistics->debug_size = 0;
	}
	else
	{
		memset(statistics, 0, sizeof(*statistics));
	}
}

/* Allocates a block and returns its address, or null if it does not fit anywhere.
   After reserving another entry, the allocator requires at least one free byte after the last block.
   Only then does it search for a gap before trying the unused tail.
   Entries stay in block order when read backwards from the end of the buffer. */
// @retail 0x22c0d0
void *c_physlib_fixed_memory::allocate_aligned(long alignment, long size, long memory_class)
{
	void *result = NULL;
	long gap_start = 0;
	long last_block_end = 0;

	if (m_count > 0)
	{
		s_fixed_memory_entry *last = &((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-m_count];

		last_block_end = last->offset + last->size;
	}

	// The new entry takes space from the unused tail.
	long limit = m_size - (m_count + 1) * (long)sizeof(s_fixed_memory_entry);

	if (last_block_end < limit)
	{
		// The allocator takes the first gap that fits after alignment.
		for (long i = 0; i < m_count; i++)
		{
			long gap_end = ((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - i].offset;

			if (gap_end >= size + gap_start)
			{
				s_fixed_memory_entry entry;
				s_fixed_memory_entry *placed = &entry;

				result = physlib_fixed_memory_place_block(alignment, gap_end, size, placed, gap_start);
				if (result)
				{
					// Only the entries move to make room.
					m_count++;
					for (long j = m_count - 1; j > i; j--)
					{
						((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - j] =
							((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-j];
					}
					((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - i] = *placed;
					break;
				}
			}
			gap_start = gap_end + ((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - i].size;
		}

		// If no gap fits, the block can follow the last one.
		if (!result)
		{
			s_fixed_memory_entry entry;

			result = physlib_fixed_memory_place_block(alignment, m_size - (m_count + 1) * (long)sizeof(s_fixed_memory_entry),
				size, &entry, gap_start);
			if (result)
			{
				m_count++;
				((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-m_count] = entry;
			}
		}
	}
	return result;
}

// Reports on the startup pool. The report includes the full pool size and counts only live blocks toward
// allocated bytes.
// @retail 0x22c390
void physlib_startup_pool_get_statistics(c_physlib_abstract_allocator *memory,
	s_physlib_fixed_pool_statistics *statistics)
{
	c_physlib_fixed_memory *storage = (c_physlib_fixed_memory *)memory;
	statistics->total_size = k_physlib_startup_pool_total_size;
	statistics->allocation_count = storage->m_count;
	statistics->allocated_size = 0;
	for (long i = 0; i < storage->m_count; i++)
	{
		s_fixed_memory_entry *entries = (s_fixed_memory_entry *)((byte *)storage->m_buffer + storage->m_size);
		statistics->allocated_size += entries[-1 - i].size;
	}
	statistics->debug_size = 0;
}
