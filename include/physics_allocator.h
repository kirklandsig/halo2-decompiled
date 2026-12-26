/* Havok allocates shapes, collision data and other physics objects through one shared allocator. */

#ifndef PHYSICS_ALLOCATOR_H
#define PHYSICS_ALLOCATOR_H

/* Both allocation calls take a byte count and a tag identifying the use of the memory.
   Pass the block size and tag to release. The three intervening slots are unused here. */
class c_havok_allocator
{
public:
	virtual void *allocate(long size, long tag) = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *allocate_block(long size, long tag) = 0;
	virtual void release(void *block, long size, long tag) = 0;
};

class c_havok_block_release_view;
extern c_havok_block_release_view *g_havok_memory_allocator;

/* Returns the shared allocator with both allocation calls available. */
inline c_havok_allocator *havok_allocator()
{
	return (c_havok_allocator *)g_havok_memory_allocator;
}

#endif
