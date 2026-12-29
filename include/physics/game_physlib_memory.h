/* The physics library uses a fixed pool at startup. During play it tries the main pool, then AI
   scratch space, then physical memory borrowed from the texture cache. */

#ifndef GAME_PHYSLIB_MEMORY_H
#define GAME_PHYSLIB_MEMORY_H

#include "physlib_memory_pools.h"

enum { k_physlib_initial_stack_bytes = 0x4000 };

/* The game installs one allocator for all physics requests. Sizes and alignments are in bytes.
   Each release finds the pool by address, even after startup, and ignores a null address. */
class c_game_physlib_memory : public c_physlib_abstract_allocator
{
public:
	c_game_physlib_memory();

	virtual void *allocate(long size, long memory_class);
	virtual void deallocate(void *address);
	virtual void *allocate_aligned(long alignment, long size, long memory_class);
	virtual void deallocate_aligned(void *address);
	virtual void *allocate_block(long size, long memory_class);
	virtual void release_block(void *address, long size, long memory_class);
	virtual void print_statistics(long stream) {}
	virtual void get_statistics(long statistics_out) {}

private:
	/* First page of the physics scratch stack. */
	__declspec(align(16)) byte stack_storage[k_physlib_initial_stack_bytes];
};

extern c_game_physlib_memory g_physlib_game_allocator;

c_physlib_abstract_allocator *__fastcall physlib_get_game_allocator(void);

#endif
