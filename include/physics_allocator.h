/* Havok allocates shapes, collision data and other physics objects through one shared allocator. */

#ifndef PHYSICS_ALLOCATOR_H
#define PHYSICS_ALLOCATOR_H

/* Both allocation calls take a byte count and a tag identifying the use of the memory.
   Pair allocate_block with release, passing the original size and tag. Memory from allocate
   goes through deallocate in c_havok_abstract_allocator (slot 1). Slots 1 to 3 are unused here. */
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

/* The allocator reclaims a block by the size that the object keeps after its virtual table. */
struct s_havok_block_header
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

#endif
