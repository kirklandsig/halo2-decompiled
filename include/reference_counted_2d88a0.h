#ifndef REFERENCE_COUNTED_2D88A0_H
#define REFERENCE_COUNTED_2D88A0_H
// Havok (third-party physics library): the allocator interface it reaches
// through g_havok_memory_allocator, and its reference-counted object base: a vtable, the
// block's size and a reference count.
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

	long field_4;
	char *stack_cursor;
	long stack_free;
	long field_10;
	void *overflow_payload;

	// a block from the top of the stack area, or from slot 9 when the area
	// is too small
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
	// The contact manager preserves this otherwise unused allocation word.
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

// a class's own operator new: a block from the allocator with the class's tag,
// its size recorded in the object
#define REFERENCED_ALLOCATION_BODY(tag) \
	{ \
		c_havok_referenced_object *object = (c_havok_referenced_object *)g_havok_block_allocator->allocate_block(size, tag); \
		object->memory_size = (unsigned short)size; \
		return object; \
	}

// Return a block using the allocation size saved in the object.
#define REFERENCED_SIZED_DELETE(tag) \
	static void operator delete(void *object) \
	{ \
		g_havok_block_allocator->release_block(object, ((c_havok_referenced_object *)object)->memory_size, tag); \
	}

// Give this class matching allocation and release operators for one tag.
#define REFERENCED_NEW_2D88A0(tag) \
	static void *operator new(unsigned int size) REFERENCED_ALLOCATION_BODY(tag) \
	REFERENCED_SIZED_DELETE(tag)

// A constructor failure hands the allocation to its tag's shared release
// function. An ordinary delete releases the block sized by the object.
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
