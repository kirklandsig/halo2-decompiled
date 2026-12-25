// @flags /O1 /Gr
// Creates and releases the memory pool that the user interface's screens and widgets are allocated from.

#include "base_definitions.h"
#include "campaign_memory_stages.h"
#include "loop_allocator.h"
#include "ui_heap_setup.h"
#include "record_pool.h"

c_physical_memory_source g_ui_physical_memory_source;
s_loop_allocator *g_ui_heap;

// game_memory_switch_stage creates the pool for the stage chosen by game_memory_select_stage.
// Stage 1 gets 1 MiB, online campaign stages 2 and 3 get 384 KiB, and offline stages 4 and 5 get 96 KiB.
// The pool reuses gaps without moving allocated blocks.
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

// @retail 0x1a479a
void user_interface_memory_pool_release(void)
{
	if (g_ui_heap)
	{
		loop_allocator_destroy(g_ui_heap);
		g_ui_heap = 0;
	}
}
