/* The physics allocator supplies temporary stack space and tagged blocks. Reference-counted objects
   store the block size so they can return the allocation through g_physlib_memory_allocator. */

#ifndef PHYSLIB_REFERENCED_OBJECTS_H
#define PHYSLIB_REFERENCED_OBJECTS_H

#include "globals.h"

/* The numbers called memory class or tag mark what a block is for. The two words mean the same.
   Release a block from allocate_block with its original size and tag.
   The masks and flags among them serve the scratch stack and the arrays. */
#define k_physlib_reference_memory_class 0x10
#define k_physlib_pair_agent_memory_class 0x1a
#define k_physlib_contact_manager_memory_class 0x1d
#define k_physlib_array_block_tag 0x12
#define k_physlib_stack_alignment_mask 15
#define k_physlib_array_unowned_flag 0x80000000
#define k_physlib_array_capacity_mask 0x7fffffff
#define k_physlib_service_memory_class 0x13
#define k_physlib_stream_memory_class 0x15
#define k_physlib_shape_memory_tag 0x22

/* List and multisphere collision agents keep up to four child agent entries inside the array object. */
enum { k_physlib_child_agent_capacity = 4 };
/* The unowned bit and k_physlib_child_agent_capacity share one word. */
#define k_physlib_child_agent_inline_storage 0x80000004

/* g_physlib_block_allocator uses this view of c_physlib_abstract_allocator in physlib_memory_pools.h.
   It names each word of scratch_stack_state for inline allocation and release.
   The scratch stack supplies temporary blocks that callers release in reverse order. */
class c_physlib_memory_allocator
{
public:
	virtual void *allocate(long size, long tag) { return 0; }
	virtual void deallocate(void *block) {}
	virtual void *allocate_aligned(long alignment, long size, long tag) { return 0; }
	virtual void deallocate_aligned(void *block) {}
	virtual void *allocate_block(long size, long tag) { return 0; }
	virtual void release_block(void *block, long size, long tag) {}
	virtual void print_statistics(long stream) {}
	virtual void get_statistics(long statistics_out) {}
	virtual ~c_physlib_memory_allocator() {}
	virtual void *allocate_stack_overflow(long size) { return 0; }
	virtual void release_stack_overflow(void *block, long size) {}

	long reference_count;
	char *stack_cursor; /* Next free byte on the scratch stack. */
	long stack_free; /* Bytes left on the current page. */
	long overflow_page; /* Address of the page that saves the previous stack state. */
	void *overflow_payload; /* First allocation on that page, initially NONE. */

	/* Return size bytes from the stack, starting a new page if the request will not fit. */
	void *allocate_stack(long size)
	{
		if (size > stack_free)
		{
			return allocate_stack_overflow(size);
		}
		char *block = stack_cursor;
		stack_cursor += size;
		stack_free -= size;
		return block;
	}

	/* Release the most recent stack allocation with its original size.
	   Releasing the first block of an overflow page restores the previous stack. */
	void release_stack(void *block, long size)
	{
		if (size != 0 && (block == overflow_payload || overflow_payload == 0))
		{
			release_stack_overflow(block, size);
		}
		else
		{
			stack_cursor -= size;
			stack_free += size;
		}
	}
};

#define g_physlib_block_allocator ((c_physlib_memory_allocator *)g_physlib_memory_allocator)

/* c_sized_reference_base in physlib_sized_reference.h has the same header and supplies its
   own operator delete. These objects choose the allocation tag in the derived class. */
class c_physlib_referenced_object
{
public:
	/* The simple contact manager and collision agents use this tag to leave the count untouched. */
	struct preserve_reference {};
	c_physlib_referenced_object(preserve_reference) {}
	unsigned short size_and_flags; /* Block size in bytes. Objects with registered names also use bit 15. */
	unsigned short reference_count;

	c_physlib_referenced_object()
	{
		reference_count = 1;
	}
	virtual ~c_physlib_referenced_object() {}
};

/* The allocation operator records the block size before the constructor runs. */
#define REFERENCED_ALLOCATION_BODY(tag) \
	{ \
		c_physlib_referenced_object *object = (c_physlib_referenced_object *) \
			g_physlib_block_allocator->allocate_block(size, tag); \
		object->size_and_flags = (unsigned short)size; \
		return object; \
	}

/* Deletion uses the saved size and the tag supplied to this macro. */
#define REFERENCED_SIZED_DELETE(tag) \
	static void __cdecl operator delete(void *object) \
	{ \
		g_physlib_block_allocator->release_block(object, \
			((c_physlib_referenced_object *)object)->size_and_flags, tag); \
	}

/* Defines allocation and deletion operators for objects with this allocation tag. If construction fails,
   the compiler's cleanup code calls operator delete as well. In the original the linker kept one copy of
   the operators that are the same. Those copies are the release functions, such as physlib_shape_block_free. */
#define PHYSLIB_REFERENCED_NEW(tag) \
	static __forceinline void *operator new(unsigned int size) REFERENCED_ALLOCATION_BODY(tag) \
	REFERENCED_SIZED_DELETE(tag)

#endif
