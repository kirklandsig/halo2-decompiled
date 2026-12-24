/* The allocator that the Havok physics code gets its memory from, g_havok_memory_allocator, with the virtual
   functions as that code calls them. */

#ifndef PHYSICS_ALLOCATOR_H
#define PHYSICS_ALLOCATOR_H

class c_allocator;
extern c_allocator *g_havok_memory_allocator;

/* allocate and allocate_4 give a block of size bytes; tag is a number for what the block is used for. A block
   from allocate_4 goes back through release, with the same size and tag. */
class c_havok_allocator
{
public:
	virtual void *allocate(long size, long tag) = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *allocate_4(long size, long tag) = 0;
	virtual void release(void *block, long size, long tag) = 0;
};

inline c_havok_allocator *havok_allocator()
{
	return (c_havok_allocator *)g_havok_memory_allocator;
}

#endif
