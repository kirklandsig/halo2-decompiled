/* Havok builds its allocators in place in g_havok_memory_block. A fixed buffer of 0x15000 bytes
   serves startup allocations, and a page pool serves the running simulation. When space runs short,
   two more fixed buffers draw on AI scratch space and physical memory as needed. */

#ifndef HAVOK_MEMORY_POOLS_H
#define HAVOK_MEMORY_POOLS_H

#include "base_definitions.h"
#include <new.h>

struct s_havok_refcount_header
{
	s_havok_refcount_header()
	{
		reference_count = 1;
	}

	long reference_count;
};

/* Fixed buffers and page pools share the same scratch stack operations. */
class c_havok_abstract_allocator : public s_havok_refcount_header
{
public:
	/* The loop keeps the stores together to match the original's code. */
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
	/* method9 saves the current stack state in a new page and returns its first allocation.
	   method10 restores the saved state and frees the page. */
	virtual void *method9(long size);
	virtual void method10(void *block, long size);

	/* When havok_set_memory_allocator releases the last reference, the allocator deletes itself. */
	void drop_reference()
	{
		if (--reference_count == 0)
			delete this;
	}

	/* Set the next free address and the number of bytes left on the scratch stack. */
	void havok_allocator_set_stack_buffer(void *buffer, long size);

	long scratch_stack_state[4];
};

struct s_havok_pool_list
{
	s_havok_pool_list()
	{
		first = 0;
	}

	long first;
};

/* The page pool groups free blocks by size so it can reuse them for later requests. */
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

	/* Return the bytes in use in the first 16 size classes as a fraction of 966656 bytes. */
	real get_used_fraction(void);

	long current_page;
	long current_page_end;
	long current_page_cursor;
	long free_lists[17];
	/* Each entry gives the largest request in bytes that the class can serve. */
	long class_sizes[17];
	/* Requests up to 0x200 bytes use the exact size to look up the class. */
	byte small_classes[0x201];
	byte unknown2ad[3];
	/* Larger requests up to 0x2000 bytes round up to the next multiple of 0x400 for lookup. */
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

/* When given only a size, the fixed allocator places its storage immediately after itself. */
struct s_havok_fixed_storage
{
	s_havok_fixed_storage() {}

	byte bytes[0x15000];
};

/* Allocations grow from the start of the buffer. Their eight-byte records grow from the end. */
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
