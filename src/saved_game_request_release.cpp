// @flags /O1 /Gr
// Save requests use the interface memory pool. Releasing a request also lowers the outstanding count.

#include "base_definitions.h"

void __stdcall user_interface_memory_pool_return_block(void *pointer);
extern long g_saved_game_request_count;

// @retail 0x2154b4
void __stdcall saved_game_request_free(void *pointer)
{
	if (pointer)
	{
		user_interface_memory_pool_return_block(pointer);
		g_saved_game_request_count--;
	}
}
