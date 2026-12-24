// @flags /O1 /Gr
/* UI_HEAP_RELEASE_BLOCK.CPP: frees a block of the user interface's memory pool
   (g_ui_heap, ui_heap_setup.cpp) */

#include "base_definitions.h"
#include "loop_allocator.h"

extern s_loop_allocator *g_ui_heap;

void loop_free(s_loop_allocator *loop, void **pointer);

// Gives a block back to the user interface memory pool.
// @retail 0x1a4826
void __stdcall user_interface_memory_pool_return_block(void *pointer)
{
	loop_free(g_ui_heap, &pointer);
}
