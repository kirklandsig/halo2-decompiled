// @flags /O1 /Gr
// Creates and releases the memory pool that the user interface's screens and widgets are allocated from.

#include "campaign_memory_stages.h"
#include "loop_allocator.h"
#include "ui_heap_setup.h"
#include "game_memory_stage_callbacks.h"

enum
{
	k_shared_ui_heap_size = 0x100000,
	k_online_campaign_ui_heap_size = 0x60000,
	k_campaign_ui_heap_size = 0x18000
};

c_physical_memory_source g_ui_physical_memory_source;
s_loop_allocator *g_ui_heap;

// Creates the UI memory pool for a memory stage, which divides the heap among the subsystems.
// game_memory_switch_stage calls this with the stage chosen by game_memory_select_stage.
// Menus, multiplayer and distributed campaigns use the shared stage and get 1 MB.
// Local and synchronous campaigns get 384 KB while connected to the online service and 96 KB otherwise.
// The pool reuses gaps without moving allocated blocks.
// @retail 0x1a474c
void __stdcall user_interface_memory_pool_create(long stage)
{
	long size;
	s_loop_allocator *pool;

	if (game_stage_is_connected_campaign(stage))
	{
		size = k_online_campaign_ui_heap_size;
	}
	else
	{
		size = (stage > _game_memory_stage_shared) ? k_campaign_ui_heap_size : k_shared_ui_heap_size;
	}

	pool = loop_allocator_create(size, &g_ui_physical_memory_source, "ui memory pool");
	g_ui_heap = pool;
	if (pool)
	{
		pool->disables_compaction = 1;
		pool->reuses_gaps = 1;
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
