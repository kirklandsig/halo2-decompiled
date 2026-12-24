// @flags /O1 /Gr
/* USER_INTERFACE_ALLOCATOR.CPP: the user interface heap ("ui memory pool", created by
   ui_heap_setup.cpp): its allocator object and the data arrays in it */

#include "base_definitions.h"
#include "data_array.h"
#include "screen_widgets.h"
#include "loop_allocator.h"

/* the allocator the user interface data arrays use (vtable 0x454a88) */
class c_user_interface_allocator : public c_data_allocator
{
public:
	virtual void *allocate(long size);
	virtual void deallocate(void *block);
};

c_user_interface_allocator g_ui_pool_allocator;

extern s_loop_allocator *g_ui_heap;
bool loop_allocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);
void window_manager_release_previous_screens(void);
void *__stdcall user_interface_memory_allocate_retry(long size, char const *file, long line);

// @retail 0x1a4742
void *c_user_interface_allocator::allocate(long size)
{
	return user_interface_memory_allocate(size);
}

// @retail 0x1a4747
void c_user_interface_allocator::deallocate(void *block)
{
	user_interface_memory_pool_return_block(block);
}

/* allocates from the heap; when it is full, frees what it can and tries once
   more */
// @retail 0x1a47b1
void *__stdcall user_interface_memory_allocate_retry(long size, char const *file, long line)
{
	void *pointer;

	if (!loop_allocate(g_ui_heap, &pointer, size, file, line))
	{
		window_manager_release_previous_screens();
		if (!loop_allocate(g_ui_heap, &pointer, size, file, line))
		{
			pointer = 0;
		}
	}
	return pointer;
}

// Allocates a block from the user interface pool, or returns null when there is no room.
// @retail 0x1a47fd
void *__stdcall user_interface_memory_allocate(unsigned int size)
{
	return user_interface_memory_allocate_retry(size, 0, 0);
}

// @retail 0x1a480d
s_record_pool *user_interface_data_new(const char *name, long maximum_count, long size)
{
	return data_new(name, maximum_count, size, 0, &g_ui_pool_allocator);
}
