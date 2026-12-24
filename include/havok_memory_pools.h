/* HAVOK_MEMORY_POOLS.H: the memory Havok allocates from (src/havok_memory_pools.cpp).
   The game builds its allocators in place, in one block of virtual memory
   (g_havok_memory_block): a fixed buffer (0x15000 bytes), a Havok pool, and two more
   fixed buffers made on demand, one in the ai's scratch buffers and one in
   physical memory. */

#ifndef HAVOK_MEMORY_POOLS_H
#define HAVOK_MEMORY_POOLS_H

#include "base_definitions.h"
#include <new.h>

/* the reference count Havok's objects start with */
struct s_havok_refcount_header
{
	s_havok_refcount_header()
	{
		reference_count = 1;
	}

	long reference_count;
};

/* Havok's memory interface (vtable 0x453760; its functions are pure) */
class c_havok_abstract_allocator : public s_havok_refcount_header
{
public:
	/* three zeros, then NONE, in one loop: its stores stay in a block of
	   their own ahead of the derived constructors' (havok_scratch_pool_initialize, 0x22c3e0) */
	c_havok_abstract_allocator()
	{
		for (long i = 0; i < 4; i++)
		{
			scratch_stack_state[i] = i == 3 ? NONE : 0;
		}
	}

	virtual void *allocate(long size, long memory_class) = 0;
	virtual void deallocate(void *address) = 0;
	virtual void *allocate_aligned(long alignment, long size, long memory_class) = 0;
	virtual void deallocate_aligned(void *address) = 0;
	virtual void *allocate16(long size, long memory_class) = 0;
	virtual void deallocate16(void *address, long size, long memory_class) = 0;
	virtual void method6(long unknown) = 0;
	virtual void method7(long unknown) = 0;
	virtual ~c_havok_abstract_allocator() {}
	/* library functions (0x2d7020, 0x2d7090) */
	virtual void *method9(long size);
	virtual void method10(void *block, long size);

	/* drops one reference; the last one deletes the allocator (havok_set_memory_allocator) */
	void drop_reference()
	{
		if (--reference_count == 0)
			delete this;
	}

	/* sets the first two of m_unknown08 (library code, havok_allocator_set_stack_buffer) */
	void havok_allocator_set_stack_buffer(void *buffer, long size);

	long scratch_stack_state[4];
};

/* one of the pool's lists, empty when built */
struct s_havok_pool_list
{
	s_havok_pool_list()
	{
		first = 0;
	}

	long first;
};

/* Havok's pool memory (vtable 0x457620; constructor 0x22c3e0) */
class c_havok_page_pool_allocator : public c_havok_abstract_allocator
{
public:
	c_havok_page_pool_allocator();

	virtual void *allocate(long size, long memory_class);
	virtual void deallocate(void *address);
	virtual void *allocate_aligned(long alignment, long size, long memory_class);
	virtual void deallocate_aligned(void *address);
	virtual void *allocate16(long size, long memory_class);
	virtual void deallocate16(void *address, long size, long memory_class);
	virtual void method6(long unknown);
	virtual void method7(long unknown);

	/* the fraction of the pool's blocks in use (0x22cb90) */
	real get_used_fraction(void);

	long current_page;
	long current_page_end;
	long current_page_cursor;
	long free_lists[17];
	/* the largest size each size class serves */
	long class_sizes[17];
	/* the size class of each size up to 0x200 */
	byte small_classes[0x201];
	byte unknown2ad[3];
	/* the size class of each multiple of 0x400 up to 0x2000 */
	long large_classes[8];
	long pool_statistics[4];
	long page_size;
	long page_overhead;
	s_havok_pool_list in_use_counts[17];
	long unknown32c;
	byte pages[0xf0340 - 0x330];
	long page_count;
	long total_block_counts[17];
	long free_block_counts[17];
	byte unknownf03cc[4];
};

/* the memory of an allocator that is built with a size alone: it lies right behind the allocator */
struct s_havok_fixed_storage
{
	s_havok_fixed_storage() {}

	byte bytes[0x15000];
};

/* a fixed buffer: allocations grow up from its start, and the table of
   them (8 bytes each) down from its end (vtable 0x4576a4; its functions
   are at 0x22c0a0..0x22c330) */
class __declspec(novtable) c_havok_fixed_memory_base : public c_havok_abstract_allocator
{
public:
	c_havok_fixed_memory_base(void *buffer, long size)
	{
		m_buffer = buffer;
		m_size = size & 0x0ffffffc;
		m_count = 0;
	}

	c_havok_fixed_memory_base(long size)
	{
		m_buffer = new (this + 1) s_havok_fixed_storage;
		m_size = size & 0x0ffffffc;
		m_count = 0;
	}

	void *m_buffer;
	long m_size;
	long m_count;
	byte unknown24[0x30 - 0x24];
};

struct s_fixed_memory_entry;

class c_havok_fixed_memory : public c_havok_fixed_memory_base
{
public:
	c_havok_fixed_memory(void *buffer, long size) :
		c_havok_fixed_memory_base(buffer, size)
	{
	}

	c_havok_fixed_memory(long size) :
		c_havok_fixed_memory_base(size)
	{
	}

	void *havok_fixed_memory_place_block(long alignment, long limit, long size, s_fixed_memory_entry *entry, long offset);

	/* havok_fixed_memory.cpp */
	virtual void *allocate(long size, long memory_class);
	virtual void deallocate(void *address);
	virtual void *allocate_aligned(long alignment, long size, long memory_class);
	virtual void deallocate_aligned(void *address);
	virtual void *allocate16(long size, long memory_class);
	virtual void deallocate16(void *address, long size, long memory_class);
	virtual void method6(long unknown) {}
	virtual void method7(long unknown) {}
};

#endif
