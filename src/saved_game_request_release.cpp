// @flags /O1 /Gr
// Save requests use the interface memory pool. Releasing a request also lowers the outstanding count.

#include "base_definitions.h"
#include "saved_game_request_release.h"
#include "ui_heap_release_block.h"
#include "profile_selection_callbacks.h"

// @retail 0x2154b4
void __stdcall saved_game_request_free(void *pointer)
{
	if (pointer)
	{
		user_interface_memory_pool_return_block(pointer);
		g_saved_game_request_count--;
	}
}
