/* The physics library builds its allocators in place in g_physlib_memory_block.
   Start with c_physlib_abstract_allocator for the common interface and physlib_memory_pools_initialize
   for the setup. A fixed buffer of 0x15000 bytes serves startup allocations, and a page pool serves
   the running simulation. When space runs short, two more fixed buffers draw on AI scratch space
   and physical memory as needed. physlib_memory_relieve_pressure can evict objects or rebuild the simulation. */

#ifndef PHYSLIB_MEMORY_POOLS_H
#define PHYSLIB_MEMORY_POOLS_H

#include "base_definitions.h"
#include <new.h>

enum
{
	/* The words of scratch_stack_state. */
	k_physlib_stack_cursor_index = 0,
	k_physlib_stack_free_index = 1,
	k_physlib_overflow_page_index = 2,
	k_physlib_overflow_payload_index = 3,
	k_physlib_stack_state_words = 4,
	k_physlib_page_storage_bytes = 0xf0340 - 0x330,
	k_pool_page_limit = 0x76,
	k_pool_page_size = 0x2000,
	k_physlib_page_class_count = 17, /* Slot zero is unused. */
	k_physlib_small_request_limit = 0x200,
	k_physlib_large_class_count = 8,
	k_physlib_pool_statistics_count = 4,
	k_physlib_startup_buffer_bytes = 0x15000
};

/* All 118 pages of 8192 bytes, including space left unused in small-block pages. */
#define k_physlib_pool_capacity_bytes 966656.0f
#define k_pool_pages_start_offset 0x4010
#define k_physlib_fixed_size_mask 0x0ffffffc

/* An allocator starts with one reference. The game keeps an extra one across physics shutdown. */
struct s_physlib_refcount_header
{
	s_physlib_refcount_header()
	{
		reference_count = 1;
	}

	long reference_count;
};

/* The interface that all allocators of the physics library share. The game's allocator, the page pool and the fixed
   buffers implement it.
   The class also keeps the state of a scratch stack, which holds short-lived memory released in reverse order.
   The scratch stack is not the scratch pool, which is one of the overflow buffers.
   A new overflow page saves the four words of the stack state at its start.
   c_physlib_memory_allocator in physlib_referenced_objects.h names the four words separately. */
class c_physlib_abstract_allocator : public s_physlib_refcount_header
{
public:
	/* Clear the scratch stack state and mark the first overflow allocation as absent.
	   The loop keeps the stores together to match the original's code. */
	c_physlib_abstract_allocator()
	{
		for (long i = 0; i < (long)k_physlib_stack_state_words; i++)
		{
			scratch_stack_state[i] = i == (long)k_physlib_overflow_payload_index ? NONE : 0;
		}
	}

	/* Allocate ordinary, aligned or raw blocks and release them with the corresponding operation.
	   Sizes and alignments are in bytes. memory_class is a tag for the kind of data, such as
	   k_physlib_array_block_tag for arrays. No pool chooses memory by it.
	   The page pool puts no header in front of a raw block. Release a raw block with its original size
	   and memory class. */
	virtual void *allocate(long size, long memory_class) = 0;
	virtual void deallocate(void *address) = 0;
	virtual void *allocate_aligned(long alignment, long size, long memory_class) = 0;
	virtual void deallocate_aligned(void *address) = 0;
	virtual void *allocate_block(long size, long memory_class) = 0;
	virtual void release_block(void *address, long size, long memory_class) = 0;
	virtual void print_statistics(long stream) = 0;
	virtual void get_statistics(long statistics_out) = 0;
	virtual ~c_physlib_abstract_allocator() {}

	/* allocate_stack_overflow saves the stack state and returns the first allocation on a new page.
	   Release that allocation last, with its original size. release_stack_overflow finds the page
	   from the stack state, ignores block, restores the previous state and frees the page. */
	virtual void *allocate_stack_overflow(long size);
	virtual void release_stack_overflow(void *block, long size);

	/* Release one reference and delete the allocator if the count reaches zero.
	   physlib_set_memory_allocator can release the last reference this way. */
	void drop_reference()
	{
		if (--reference_count == 0)
			delete this;
	}

	/* Set the next free address and the number of bytes left on the scratch stack. */
	void physlib_allocator_set_stack_buffer(void *buffer, long size);

	/* Next address, free bytes, overflow page and its first allocation (NONE before the first overflow). */
	long scratch_stack_state[k_physlib_stack_state_words];
};

/* The page pool keeps one counter per size class. A failed refill still counts as an allocation, as in the original. */
struct s_physlib_pool_in_use_count
{
	s_physlib_pool_in_use_count()
	{
		count = 0;
	}

	long count;
};

/* The page pool groups free blocks by size so it can reuse them for later requests.
   The statistics skip the unused class zero in each array. */
class c_physlib_page_pool_allocator : public c_physlib_abstract_allocator
{
public:
	c_physlib_page_pool_allocator();

	/* allocate and allocate_aligned return blocks with a header so the caller can free them
	   without supplying the size. The 8192-byte block limit includes the 16-byte header.
	   allocate_aligned also reserves alignment extra bytes. Both return null if the block will not fit. */

	virtual void *allocate(long size, long memory_class);
	virtual void deallocate(void *address);
	virtual void *allocate_aligned(long alignment, long size, long memory_class);
	virtual void deallocate_aligned(void *address);

	/* Return a raw block of at least size bytes from the free list for its size class.
	   Return null above 8192 bytes or if the pool cannot refill the size class. */
	virtual void *allocate_block(long size, long memory_class);

	/* Put the block back on the free list for its size class. Supply the original requested size.
	   An oversized release invokes the pool's error handler. */
	virtual void release_block(void *address, long size, long memory_class);

	/* print_statistics writes a message saying that statistics are disabled.
	   get_statistics writes four longs at statistics_out. They give page bytes including overhead,
	   block bytes from in_use_counts at full class sizes, then pool_statistics[2] and pool_statistics[3]. */
	virtual void print_statistics(long stream);
	virtual void get_statistics(long statistics_out);

	/* Return the bytes in use in size classes 1 through 16 as a fraction of 966656 bytes. */
	real get_used_fraction(void);

	long current_page; /* Start of the page shared by small blocks. */
	long current_page_end; /* Small blocks leave the last 64 bytes unused. */
	long current_page_cursor; /* Address of the next small block. */
	long free_lists[k_physlib_page_class_count]; /* Each free block starts with the next address. */
	/* Each entry gives the largest request in bytes that the class can serve. */
	long class_sizes[k_physlib_page_class_count];

	/* Requests up to 0x200 bytes use the exact size to look up the class. */
	byte small_classes[k_physlib_small_request_limit + 1];
	byte unknown2ad[3];

	/* Larger requests up to 0x2000 bytes round up to the next multiple of 0x400 for lookup. */
	long large_classes[k_physlib_large_class_count];
	long pool_statistics[k_physlib_pool_statistics_count]; /* Refills increment the page count in slot zero. The other slots stay zero. */
	long page_size; /* Bytes per page. */
	long page_overhead; /* Extra bytes per page in the statistics report. */
	s_physlib_pool_in_use_count in_use_counts[k_physlib_page_class_count];
	long unknown32c;

	/* The pages array spans the allocator from offset 0x330 up to page_count at 0xf0340.
	   The initial scratch stack uses 16 KiB. The first pool page starts 0x4010 bytes
	   into the array, leaving 16 extra bytes for alignment before the pool pages. */
	byte pages[k_physlib_page_storage_bytes];
	long page_count;
	long total_block_counts[k_physlib_page_class_count];
	long free_block_counts[k_physlib_page_class_count];
	byte unknownf03cc[4];
};

/* When given only a size, the fixed allocator places its storage immediately after itself. */
struct s_physlib_fixed_storage
{
	s_physlib_fixed_storage() {}

	byte bytes[k_physlib_startup_buffer_bytes];
};

/* Allocations grow from the start of the buffer. Their eight-byte records grow from the end. */
class __declspec(novtable) c_physlib_fixed_memory_base : public c_physlib_abstract_allocator
{
public:
	c_physlib_fixed_memory_base(void *buffer, long size)
	{
		m_buffer = buffer;
		m_size = size & k_physlib_fixed_size_mask;
		m_count = 0;
	}

	c_physlib_fixed_memory_base(long size)
	{
		m_buffer = new (this + 1) s_physlib_fixed_storage;
		m_size = size & k_physlib_fixed_size_mask;
		m_count = 0;
	}

	void *m_buffer;
	long m_size; /* Usable bytes, rounded down to a multiple of four. */
	long m_count; /* Live blocks, one entry per block. */
	byte unknown24[0x30 - 0x24];
};

/* The fixed allocator keeps one entry for each live block. The entries grow down from the end of the buffer.
   Counted from that end, entry i is at [-1 - i]. */
struct s_fixed_memory_entry
{
	long offset; /* Bytes from the start of the buffer. */
	long size; /* Bytes requested. */
};

class c_physlib_block_release_view;

/* The startup and overflow pools reuse gaps between live blocks without moving the blocks. */
class c_physlib_fixed_memory : public c_physlib_fixed_memory_base
{
public:
	c_physlib_fixed_memory(void *buffer, long size) :
		c_physlib_fixed_memory_base(buffer, size)
	{
	}

	c_physlib_fixed_memory(long size) :
		c_physlib_fixed_memory_base(size)
	{
	}

	/* Place a block between offset and limit, fill in its entry and return its address.
	   Alignment 1 leaves the offset alone. Alignments 2, 4, 8 and 16 round it up to a 16-byte boundary.
	   On failure return null and leave the entry untouched. */
	void *physlib_fixed_memory_place_block(
		long alignment, long limit, long size, s_fixed_memory_entry *entry, long offset);

	virtual void *allocate(long size, long memory_class);
	virtual void deallocate(void *address);
	virtual void *allocate_aligned(long alignment, long size, long memory_class);
	virtual void deallocate_aligned(void *address);
	virtual void *allocate_block(long size, long memory_class);
	virtual void release_block(void *address, long size, long memory_class);

	/* Fixed pools use the separate reports in physlib_fixed_memory.h. These methods do nothing. */
	virtual void print_statistics(long stream) {}
	virtual void get_statistics(long statistics_out) {}
};

enum e_physlib_memory_phase
{
	_physlib_memory_phase_inactive = 0,
	_physlib_memory_phase_startup = 1,
	_physlib_memory_phase_runtime = 2
};

/* Startup uses only the startup pool. Runtime tries the page pool, then the scratch and physical pools.
   Pool initialization selects startup (1). Unless g_physlib_memory_mode_locked is set, starting the
   simulation selects runtime (2) after world creation and stopping it restores startup.
   Pool disposal selects inactive (0). */
extern long g_physlib_memory_phase;
extern c_physlib_abstract_allocator *g_physlib_startup_pool;
extern c_physlib_abstract_allocator *g_physlib_runtime_pool;
extern c_physlib_fixed_memory *g_physlib_scratch_pool;
extern bool g_physlib_rebuilding_simulation;
extern bool g_physlib_cleanup_in_progress;

/* Builds the startup and runtime allocators in the shared block and selects the startup phase.
   physlib_memory_allocate_block must have made the block before. The startup buffer begins immediately after
   its allocator. Only this construction writes the abstract allocator's virtual table pointer, as in the original. */
void __fastcall physlib_memory_pools_initialize(void);

/* Releases any overflow pools, destroys both main allocators and marks the physics library's memory inactive. */
void __fastcall physlib_memory_pools_dispose(void);

/* Allocates a page-aligned block of virtual memory for the physics library's allocators. */
void __fastcall physlib_memory_allocate_block(void);

/* Reserves the AI scratch buffer and builds a fixed overflow pool on its aligned portion. */
void __fastcall physlib_scratch_pool_initialize(void);

/* Relieve high or critical memory pressure by evicting objects and rebuilding the simulation as needed.
   Skip nested cleanup. The first attempt considers objects on the garbage list. The second also allows
   crates. The third also allows bipeds and vehicles without a controlling player.
   An island is a group of bodies simulated together.
   Search fixed and inactive islands before active ones.
   If pressure stays high or critical, rebuild every eight evictions within an attempt.
   A failed eviction on the first attempt also triggers a rebuild unless one ran in the last ten ticks. */
void __fastcall physlib_memory_relieve_pressure(void);

/* Destroys the overflow allocators and returns the AI scratch buffer and physical memory. */
void __fastcall physlib_overflow_pools_dispose(void);

/* Return the existing pool or borrow 8 MiB from the texture cache, halving on failure down to 1 MiB.
   If all requests fail, the function still returns a pool with a null buffer and a size of 512 KiB. */
c_physlib_abstract_allocator *__fastcall physlib_physical_pool_get(void);

/* Returns the allocator that physlib_set_memory_allocator installed for all blocks of the physics library.
   The type declares only release_block with its arguments, so a caller casts it to reach the rest. */
c_physlib_block_release_view *__fastcall physlib_get_memory_allocator(void);

#endif
