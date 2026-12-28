/* A loop allocator manages a pool of memory blocks in address order.
   The object pool can move blocks together to make room. Voice and user interface pools
   reuse gaps and disable compaction. Resizing a block can still move it. */

#ifndef LOOP_ALLOCATOR_H
#define LOOP_ALLOCATOR_H

#include "base_definitions.h"

enum
{
	k_loop_allocator_name_capacity = 0x20, /* includes the terminating zero */
	k_loop_allocator_overhead = 0x50       /* pool header and room to align the first block to 16 bytes */
};

/* The source supplies the whole pool in one allocation of size bytes. The base implementation
   returns NULL and ignores releases. */
class c_memory_source
{
public:
	virtual void *allocate(long size) { return 0; }
	virtual void release(void *block) {}
};

enum { k_physical_memory_source_default = 2 };

/* The voice chat, UI and saved game pools take whole pages from the top of the current physical memory stage.
   Releasing a pool does nothing. The pages become available again when the stage ends. */
class c_physical_memory_source : public c_memory_source
{
public:
	c_physical_memory_source() : unused_value(k_physical_memory_source_default) {}

	/* Allocates size bytes from the current physical memory stage, rounded up to whole pages.
	   Returns NULL if the stage has no room or the address is zero. */
	virtual void *allocate(long size);
	virtual void release(void *block) {}

	/* Allocation and release both ignore this value. */
	long unused_value;
};

/* The pool links blocks by this header, immediately before the caller's data. */
struct s_loop_block
{
	long size;     /* bytes including headers and alignment padding */
	void **owner;  /* pointer to update when the block moves, NULL when compaction is off */
	s_loop_block *next;
	s_loop_block *previous;
};

/* Pools with debug headers put the allocation site and time just before each regular header. */
struct s_loop_block_debug_header
{
	dword signature; /* 'head' */
	char const *file;
	long line;
	dword time; /* milliseconds from GetTickCount */
};

/* Each pool starts with this header. Its live blocks form a list in address order. */
struct s_loop_allocator
{
	dword signature; /* 'pool' */
	char name[k_loop_allocator_name_capacity];
	c_memory_source *source; /* NULL for storage supplied by the caller without a release function */
	byte *base;              /* first usable byte, aligned to 16 bytes */
	long size;               /* bytes available for blocks, excluding the pool header */
	long free;               /* total unused bytes, including gaps */
	s_loop_block *first;
	s_loop_block *last;
	byte disables_compaction;
	byte reuses_gaps;
	/* The allocator never reads this flag. */
	byte voice_pool_flag; /* Voice chat and voice mail set this to one. */
	bool debug_headers;
};

/* Creates an empty pool with size bytes for blocks and returns it, or NULL if the allocation fails.
   The memory for the pool and its overhead comes from source, or from virtual memory if source is NULL.
   A new pool allows compaction and does not reuse gaps. To change that, set disables_compaction and
   reuses_gaps after this call or after loop_allocator_initialize. */
s_loop_allocator *loop_allocator_create(long size, c_memory_source *source, const char *name);

/* Set up a pool in caller-supplied storage of at least size + k_loop_allocator_overhead bytes. */
void loop_allocator_initialize(s_loop_allocator *loop, long size, const char *name, c_memory_source *source);

/* Clear the header and return the pool to its source. Requires a non-NULL source. */
void loop_allocator_destroy(s_loop_allocator *loop);

/* Returns true if the pool allocates size bytes of data and stores the data address in *pointer.
   On failure it returns false and leaves *pointer unchanged.
   By default only space at the end can be used. Pools that reuse gaps try interior gaps,
   then the start, then the end. Allocation never compacts the pool.
   For movable blocks the caller must keep the pointer slot valid because compaction writes
   the new address there. Debug headers record file and line. */
bool __fastcall loop_allocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);

/* Unlink the block without moving its neighbors or clearing the caller's pointer. */
void __fastcall loop_free(s_loop_allocator *loop, void **pointer);

/* Returns true if the block is resized to size bytes.
   The block stays in place if possible. Otherwise the allocator moves the data and updates *pointer.
   With debug headers the last block needs one extra debug header's worth of room to grow in place.
   If there is no room, the allocator returns false and keeps the original block. */
bool __fastcall loop_reallocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);

/* Pack live blocks at the start and update their owners. Do nothing if compaction is disabled. */
void __fastcall loop_compact(s_loop_allocator *loop);

#endif
