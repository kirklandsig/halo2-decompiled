// The physics allocator supplies temporary stack space and tagged blocks. Reference-counted objects
// store the block size so they can return the allocation through g_havok_memory_allocator.

#ifndef HAVOK_REFERENCED_OBJECTS_H
#define HAVOK_REFERENCED_OBJECTS_H
#include "globals.h"

class c_havok_memory_allocator
{
public:
	virtual void *allocate(long size, long tag) { return 0; }
	virtual void release(void *block) {}
	virtual void *allocate_aligned(long alignment, long size, long tag) { return 0; }
	virtual void release_aligned(void *block) {}
	virtual void *allocate_block(long size, long tag) { return 0; }
	virtual void release_block(void *block, long size, long tag) {}
	virtual void slot6() {}
	virtual void slot7() {}
	virtual void slot8() {}
	virtual void *allocate_stack_overflow(long size) { return 0; }
	virtual void release_stack_overflow(void *block, long size) {}

	long reference_count;
	char *stack_cursor;
	long stack_free;
	long field_10;
	void *overflow_payload;

	// Requests that exceed the remaining stack space go to the overflow allocator in slot 9.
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

#define g_havok_block_allocator ((c_havok_memory_allocator *)g_havok_memory_allocator)

class c_havok_referenced_object
{
public:
	// The simple contact manager uses this option to leave the reference count untouched.
	struct preserve_reference {};
	c_havok_referenced_object(preserve_reference) {}
	unsigned short memory_size;
	unsigned short reference_count;

	c_havok_referenced_object()
	{
		reference_count = 1;
	}
	virtual ~c_havok_referenced_object() {}
};

// The allocation operator records the block size before the constructor runs.
#define REFERENCED_ALLOCATION_BODY(tag) \
	{ \
		c_havok_referenced_object *object = (c_havok_referenced_object *)g_havok_block_allocator->allocate_block(size, tag); \
		object->memory_size = (unsigned short)size; \
		return object; \
	}

// Ordinary deletion uses the saved size and the tag supplied to this macro.
#define REFERENCED_SIZED_DELETE(tag) \
	static void operator delete(void *object) \
	{ \
		g_havok_block_allocator->release_block(object, ((c_havok_referenced_object *)object)->memory_size, tag); \
	}

#define HAVOK_REFERENCED_NEW(tag) \
	static void *operator new(unsigned int size) REFERENCED_ALLOCATION_BODY(tag) \
	REFERENCED_SIZED_DELETE(tag)

// If construction fails, the shared release function for this tag returns the block.
// Ordinary deletion uses the size stored in the object.
#define REFERENCED_NEW_WITH_RELEASE(tag, block_type, release_function) \
	enum allocation_category { block_category = tag }; \
	static void *operator new(unsigned int size, allocation_category category = block_category) \
		REFERENCED_ALLOCATION_BODY(category) \
	static void __cdecl operator delete(void *block, allocation_category) \
	{ \
		release_function((block_type *)block); \
	} \
	REFERENCED_SIZED_DELETE(tag)

#endif
