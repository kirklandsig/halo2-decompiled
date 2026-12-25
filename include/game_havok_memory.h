// The allocator through which the physics library gets its memory from the game
// (src/game_havok_memory.cpp). It owns the aligned storage for the first stack page of the library.
#ifndef GAME_HAVOK_MEMORY_H
#define GAME_HAVOK_MEMORY_H

#include "havok_memory_pools.h"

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
	__declspec(align(16)) byte stack_storage[0x4000];
};

extern c_game_havok_memory g_havok_game_allocator;

c_havok_abstract_allocator *__fastcall havok_get_game_allocator(void);

#endif
