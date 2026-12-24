// @flags /O1 /Gr
#include "base_definitions.h"
#include "loop_allocator.h"

c_physical_memory_source g_ui_physical_memory_source;
s_loop_allocator *g_ui_heap;

// Creates the user interface memory pool, with a size that depends on the stage the game is in.
// @retail 0x1a474c
void __stdcall user_interface_memory_pool_create(long stage)
{
	long size;
	s_loop_allocator *loop;

	if (game_stage_is_connected_campaign(stage))
	{
		size = 0x60000;
	}
	else
	{
		size = (stage > 1) ? 0x18000 : 0x100000;
	}

	loop = loop_allocator_create(size, &g_ui_physical_memory_source, "ui memory pool");
	g_ui_heap = loop;
	if (loop)
	{
		loop->disables_compaction = 1;
		loop->reuses_gaps = 1;
	}
}

// Releases the user interface memory pool, if there is one.
// @retail 0x1a479a
void user_interface_memory_pool_release(void)
{
	if (g_ui_heap)
	{
		loop_allocator_destroy(g_ui_heap);
		g_ui_heap = 0;
	}
}