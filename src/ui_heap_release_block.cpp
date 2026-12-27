// @flags /O1 /Gr

#include "loop_allocator.h"
#include "ui_heap_release_block.h"
#include "ui_heap_setup.h"

// Frees a block in the UI heap. The caller's pointer still holds the old address.
// @retail 0x1a4826
void __stdcall user_interface_memory_pool_return_block(void *pointer)
{
	loop_free(g_ui_heap, &pointer);
}
