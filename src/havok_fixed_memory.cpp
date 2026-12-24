// @flags /O2 /arch:SSE /Gr
/* HAVOK_FIXED_MEMORY.CPP: the fixed buffer allocator Havok's memory uses
   (vtable 0x4576a4; havok_memory_pools.h): allocations grow up from the buffer's
   start and their table (an offset and a size each) down from its end */

#include <string.h>
#include "base_definitions.h"
#include "havok_memory_pools.h"

struct s_fixed_memory_entry
{
	long offset;
	long size;
};

/* places an allocation at the offset (rounded up to 16 bytes for an
   alignment above 1) when it ends within the limit, and fills its entry */
// @retail 0x22c330
inline void *c_havok_fixed_memory::havok_fixed_memory_place_block(long alignment, long limit,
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
		case 16:
		{
			long aligned_offset = (offset + 15) & ~15;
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

// @retail 0x22c0a0
void *c_havok_fixed_memory::allocate(long size, long memory_class)
{
	return allocate_aligned(1, size, memory_class);
}

// @retail 0x22c0c0
void c_havok_fixed_memory::deallocate(void *address)
{
	deallocate_aligned(address);
}

/* drops the allocation's entry from the table */
// @retail 0x22c280
void c_havok_fixed_memory::deallocate_aligned(void *address)
{
	for (long i = 0; i < m_count; i++)
	{
		if ((byte *)m_buffer + ((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - i].offset == address)
		{
			for (long j = i; j < m_count - 1; j++)
			{
				((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - j] = ((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-2 - j];
			}
			m_count--;
			return;
		}
	}
}

// @retail 0x22c300
void *c_havok_fixed_memory::allocate16(long size, long memory_class)
{
	return allocate_aligned(16, size, memory_class);
}

// @retail 0x22c320
void c_havok_fixed_memory::deallocate16(void *address, long size, long memory_class)
{
	deallocate_aligned(address);
}

/* what the fixed buffers report: the header's size, the bytes allocated and
   the allocations */
struct s_fixed_memory_statistics
{
	long header_size;
	long allocated_size;
	long unknown08;
	long allocation_count;
	long unknown10;
};

struct s_fixed_memory_statistics_16
{
	long header_size;
	long allocated_size;
	long allocation_count;
	long unknown0c;
};

// @retail 0x22cbd0
void fixed_memory_get_statistics(c_havok_fixed_memory *memory, s_fixed_memory_statistics *statistics)
{
	if (memory)
	{
		statistics->header_size = 0x30;
		statistics->allocation_count = memory->m_count;
		statistics->allocated_size = 0;
		for (long i = 0; i < memory->m_count; i++)
		{
			s_fixed_memory_entry *entries = (s_fixed_memory_entry *)((byte *)memory->m_buffer + memory->m_size);

			statistics->allocated_size += entries[-1 - i].size;
		}
		statistics->unknown10 = 0;
	}
	else
	{
		memset(statistics, 0, sizeof(*statistics));
	}
}

// @retail 0x22cc30
void fixed_memory_get_statistics_16(c_havok_fixed_memory *memory, s_fixed_memory_statistics_16 *statistics)
{
	if (memory)
	{
		statistics->header_size = 0x30;
		statistics->allocation_count = memory->m_count;
		statistics->allocated_size = 0;
		for (long i = 0; i < memory->m_count; i++)
		{
			s_fixed_memory_entry *entries = (s_fixed_memory_entry *)((byte *)memory->m_buffer + memory->m_size);

			statistics->allocated_size += entries[-1 - i].size;
		}
		statistics->allocation_count = memory->m_count;
		statistics->unknown0c = 0;
	}
	else
	{
		memset(statistics, 0, sizeof(*statistics));
	}
}


// @retail 0x22c0d0
void *c_havok_fixed_memory::allocate_aligned(long alignment, long size, long memory_class)
{
	void *result = NULL;
	long offset = 0;
	long used = 0;

	if (m_count > 0)
	{
		s_fixed_memory_entry *last = &((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-m_count];

		used = last->offset + last->size;
	}

	long limit = m_size - (m_count + 1) * (long)sizeof(s_fixed_memory_entry);

	if (used < limit)
	{
		for (long i = 0; i < m_count; i++)
		{
			long gap_end = ((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - i].offset;

			if (gap_end >= size + offset)
			{
				s_fixed_memory_entry entry;
				s_fixed_memory_entry *placed = &entry;

				result = havok_fixed_memory_place_block(alignment, gap_end, size, placed, offset);
				if (result)
				{
					m_count++;
					for (long j = m_count - 1; j > i; j--)
					{
						((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - j] = ((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-j];
					}
					((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - i] = *placed;
					break;
				}
			}
			offset = gap_end + ((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - i].size;
		}

		if (!result)
		{
			s_fixed_memory_entry entry;

			result = havok_fixed_memory_place_block(alignment, m_size - (m_count + 1) * (long)sizeof(s_fixed_memory_entry),
				size, &entry, offset);
			if (result)
			{
				m_count++;
				((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-m_count] = entry;
			}
		}
	}
	return result;
}


// Reports the startup pool size, the number of live allocations and their total size in bytes.
// @retail 0x22c390
void havok_startup_pool_get_statistics(c_havok_abstract_allocator *memory, s_fixed_memory_statistics_16 *statistics)
{
    c_havok_fixed_memory *storage = (c_havok_fixed_memory *)memory;
    statistics->header_size = 0x15040;
    statistics->allocation_count = storage->m_count;
    statistics->allocated_size = 0;
    for (long i = 0; i < storage->m_count; i++)
    {
        s_fixed_memory_entry *entries = (s_fixed_memory_entry *)((byte *)storage->m_buffer + storage->m_size);
        statistics->allocated_size += entries[-1 - i].size;
    }
    statistics->unknown0c = 0;
}

/* the size class of an allocation: 1 to 16, or NONE past 0x2000 */
static __forceinline long pool_size_class(long size)
{
    if (size <= 8)
        return 1;
    if (size <= 16)
        return 2;
    if (size <= 32)
        return 3;
    if (size <= 48)
        return 4;
    if (size <= 64)
        return 5;
    if (size <= 96)
        return 6;
    if (size <= 128)
        return 7;
    if (size <= 160)
        return 8;
    if (size <= 192)
        return 9;
    if (size <= 256)
        return 10;
    if (size <= 320)
        return 11;
    if (size <= 512)
        return 12;
    if (size <= 1024)
        return 13;
    if (size <= 2048)
        return 14;
    if (size <= 4096)
        return 15;
    if (size <= 8192)
        return 16;
    return NONE;
}

// @retail 0x22c3e0
c_havok_page_pool_allocator::c_havok_page_pool_allocator()
{
    unknown18 = 0;
    unknown1c = 0;
    unknown20 = 0;
    page_count = 0;
    memset(unknownf0344, 0, sizeof(unknownf0344));
    memset(unknownf0388, 0, sizeof(unknownf0388));
    for (long i = 16; i >= 0; i--)
        unknown24[i] = 0;
    for (long size = 0; size <= 0x200; size++)
    {
        long size_class = pool_size_class(size);
        small_classes[size] = (byte)size_class;
        class_sizes[size_class] = size;
    }
    for (long i = 0; i < 8; i++)
    {
        long size = (i + 1) * 0x400;
        long size_class = pool_size_class(size);
        large_classes[i] = size_class;
        class_sizes[size_class] = size;
    }
    unknown2d0[0] = 0;
    unknown2d0[1] = 0;
    unknown2d0[2] = 0;
    unknown2d0[3] = 0;
    page_size = 0x2000;
    unknown2e4 = 0x40;
    havok_allocator_set_stack_buffer((void *)(((dword)pages + 0xf) & ~0xf), 0x4000);
}


struct s_physics_pool_statistics
{
    long allocated, pages, used_pages, page_size, free_size;
    real used_fraction;
    struct s_entry { long size, stride, count, used; } entries[16];
    long metadata_size, entry_count;
};

struct s_havok_page_pool_view
{
    byte unknown00[0x1c];
    long field_1c;
    long field_20;
    byte unknown24[0x6c - 0x24];
    long field_6c[16];
    byte unknownac[0xf0340 - 0xac];
    long field_f0340;
    byte unknownf0344[4];
    long field_f0348[16];
    byte unknownf0388[4];
    long field_f038c[16];
};

// Reports the runtime pool capacity, used pages, remaining space in the current page and fraction in use.
// @retail 0x22cb00
void havok_runtime_pool_get_statistics(c_havok_abstract_allocator *memory, s_physics_pool_statistics *statistics)
{
    s_havok_page_pool_view *storage = (s_havok_page_pool_view *)memory;
    statistics->allocated = 0xf03d0;
    statistics->pages = 0x76;
    statistics->used_pages = storage->field_f0340;
    statistics->page_size = 0x2000;
    statistics->free_size = storage->field_1c - storage->field_20 + 1;
    long used = 0;
    for (long i = 15; i >= 0; --i)
    {
        used += (storage->field_f0348[i] - storage->field_f038c[i]) * storage->field_6c[i];
    }
    statistics->used_fraction = (real)used * (1.0f / 966656.0f);
    statistics->entry_count = 16;
    statistics->metadata_size = 0;
    memset(statistics->entries, 0, sizeof(statistics->entries));
}

/* the fraction of the pool's blocks in use */
// @retail 0x22cb90
real c_havok_page_pool_allocator::get_used_fraction(void)
{
    s_havok_page_pool_view *storage = (s_havok_page_pool_view *)this;
    long used = 0;
    for (long i = 15; i >= 0; --i)
    {
        used += (storage->field_f0348[i] - storage->field_f038c[i]) * storage->field_6c[i];
    }
    return (real)used * (1.0f / 966656.0f);
}
