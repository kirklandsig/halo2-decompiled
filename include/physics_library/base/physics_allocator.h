/* The physics library allocates shapes, collision data and other physics objects through one shared allocator. */

#ifndef PHYSICS_ALLOCATOR_H
#define PHYSICS_ALLOCATOR_H

/* The allocator with the calls that the game makes. Both allocation calls take a byte count and a tag
   identifying the use of the memory. A block from allocate_block goes back through release with its
   original size and tag, memory from allocate through deallocate. deallocate and the two aligned calls
   are named after c_physlib_abstract_allocator in physlib_memory_pools.h. Nothing calls them through this view. */
class c_physlib_allocator
{
public:
	virtual void *allocate(long size, long tag) = 0;
	virtual void deallocate(void *address) = 0;
	virtual void *allocate_aligned(long alignment, long size, long tag) = 0;
	virtual void deallocate_aligned(void *address) = 0;
	virtual void *allocate_block(long size, long tag) = 0;
	virtual void release(void *block, long size, long tag) = 0;
};

class c_physlib_block_release_view;
extern c_physlib_block_release_view *g_physlib_memory_allocator;

/* The declared type of g_physlib_memory_allocator gives only release_block its parameters.
   The cast lets callers pass a size and tag to allocate and allocate_block. */
inline c_physlib_allocator *physlib_allocator()
{
	return (c_physlib_allocator *)g_physlib_memory_allocator;
}

/* The start of a reference-counted object of the physics library. The allocator takes the object's
   address and the size stored just after its virtual table pointer. */
struct s_physlib_block_header
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

#endif
