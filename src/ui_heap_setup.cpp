// @flags /O1 /Gr
// Creates and releases the memory pool that the user interface's screens and widgets are allocated from.

#include "base_definitions.h"
#include "campaign_memory_stages.h"
#include "loop_allocator.h"
#include "ui_heap_setup.h"
#include "record_pool.h"
#include "game_memory_stage_callbacks.h"

enum
{
	k_shared_ui_heap_size = 0x100000,
	k_online_campaign_ui_heap_size = 0x60000,
	k_campaign_ui_heap_size = 0x18000
};

c_physical_memory_source g_ui_physical_memory_source;
s_loop_allocator *g_ui_heap;

// game_memory_switch_stage creates the pool for the stage chosen by game_memory_select_stage.
// Local campaigns get smaller pools than the shared stage, with extra space when connected to the online service.
// The pool reuses gaps without moving allocated blocks.
// @retail 0x1a474c
void __stdcall user_interface_memory_pool_create(long stage)
{
	long size;
	s_loop_allocator *loop;

	if (game_stage_is_connected_campaign(stage))
	{
		size = k_online_campaign_ui_heap_size;
	}
	else
	{
		size = (stage > _game_memory_stage_shared) ? k_campaign_ui_heap_size : k_shared_ui_heap_size;
	}

	loop = loop_allocator_create(size, &g_ui_physical_memory_source, "ui memory pool");
	g_ui_heap = loop;
	if (loop)
	{
		loop->disables_compaction = 1;
		loop->reuses_gaps = 1;
	}
}

// Destroy the pool now. Its physical pages become available when the memory stage ends.
// @retail 0x1a479a
void user_interface_memory_pool_release(void)
{
	if (g_ui_heap)
	{
		loop_allocator_destroy(g_ui_heap);
		g_ui_heap = 0;
	}
}
