// @flags /O1 /Gr
// Returns save requests to the interface memory pool and lowers the outstanding request count.
// A pending map load waits for the last request to be freed, even if its write has already finished.

#include "saved_game_request_release.h"
#include "ui_heap_release_block.h"
#include "profile_selection_callbacks.h"

// @retail 0x2154b4
void __stdcall saved_game_request_free(s_storage_request *request)
{
	if (request)
	{
		user_interface_memory_pool_return_block(request);
		g_saved_game_request_count--;
	}
}
