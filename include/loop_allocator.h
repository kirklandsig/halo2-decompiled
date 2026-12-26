/* Loop allocators manage blocks in the object, voice and user interface pools. */

#ifndef LOOP_ALLOCATOR_H
#define LOOP_ALLOCATOR_H

#include "base_definitions.h"

/* The memory source supplies the whole pool. The loop allocator manages individual blocks. */
class c_memory_source
{
public:
	virtual void *allocate(long size) { return 0; }
	virtual void release(void *block) {}
};

/* The voice and UI pools take whole pages from the top of the current physical memory stage.
   Releasing a pool does nothing. The pages become available again when the stage ends. */
class c_physical_memory_source : public c_memory_source
{
public:
	/* Both g_voice_physical_memory_source and g_ui_physical_memory_source store 2 after
	   the vtable pointer in the original's static data. */
	c_physical_memory_source() : unknown04(2) {}
	virtual void *allocate(long size);
	virtual void release(void *block) {}

	long unknown04;
};

/* The size includes this header and the optional debug header that precedes it.
   When a block moves, the allocator writes the new data address through owner. */
struct s_loop_block
{
	long size;
	void **owner;
	s_loop_block *next;
	s_loop_block *previous;
};

/* The 'head' signature marks a record of the allocation site and time in milliseconds. */
struct s_loop_block_debug_header
{
	dword signature;
	char const *file;
	long line;
	dword time;
};

/* What a pool needs besides its size: room for s_loop_allocator and for aligning the first block to 16 bytes. */
enum { k_loop_allocator_overhead = 0x50 };

struct s_loop_allocator
{
	dword signature;
	char name[0x20];
	c_memory_source *source;
	byte *base;
	long size;
	long free;
	s_loop_block *first;
	s_loop_block *last;
	byte disables_compaction;
	byte reuses_gaps;
	byte field3e;
	bool debug_headers;
};

s_loop_allocator *loop_allocator_create(long size, c_memory_source *source, const char *name);
void loop_allocator_initialize(s_loop_allocator *loop, long size, const char *name, c_memory_source *source);
void loop_allocator_destroy(s_loop_allocator *loop);
/* By default, new blocks go at the end. Pools that reuse gaps try interior gaps first, then the start and
   finally the end. If blocks can move, the caller must keep the pointer slot alive so compaction can
   update it. */
bool __fastcall loop_allocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);

/* Unlink the block without moving its neighbors or clearing the caller's pointer. */
void __fastcall loop_free(s_loop_allocator *loop, void **pointer);

/* The in-place size check starts at the regular header, even when the size includes a debug header. */
bool __fastcall loop_reallocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);

/* Pack the live blocks against the start of the pool, leaving one free span at the end. Each moved block
   carries its debug header and supplies the pointer to update. */
void __fastcall loop_compact(s_loop_allocator *loop);

#endif
