/* Havok uses a fixed pool at startup. During play it tries the main pool, then AI scratch space,
   then physical memory borrowed from the texture cache. */

#ifndef GAME_HAVOK_MEMORY_H
#define GAME_HAVOK_MEMORY_H

#include "havok_memory_pools.h"

enum { k_havok_initial_stack_bytes = 0x4000 };

/* The game installs one allocator for all physics requests. Sizes and alignments are in bytes.
   Each release finds the pool by address, even after startup, and ignores a null address. */
class c_game_havok_memory : public c_havok_abstract_allocator
{
public:
	c_game_havok_memory();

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
	__declspec(align(16)) byte stack_storage[k_havok_initial_stack_bytes];
};

extern c_game_havok_memory g_havok_game_allocator;

c_havok_abstract_allocator *__fastcall havok_get_game_allocator(void);

#endif
