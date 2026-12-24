// @flags /O1 /Gr
/* Frees memory of the user interface's pool, which ui_heap_setup.cpp creates. */

#include "base_definitions.h"
#include "loop_allocator.h"

extern s_loop_allocator *g_ui_heap;

void loop_free(s_loop_allocator *loop, void **pointer);

// Gives a block back to the pool. The caller's own pointer is not cleared.
// @retail 0x1a4826
void __stdcall user_interface_memory_pool_return_block(void *pointer)
{
	loop_free(g_ui_heap, &pointer);
}
