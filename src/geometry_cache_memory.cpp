// @flags /O2 /Gr
/* The geometry cache gets a new allocation whenever the game's memory stage changes.
   The blocks in it are managed by geometry_cache_blocks.cpp. */

#include "base_definitions.h"
#include "physical_memory_stages.h"
#include "physical_memory.h"
#include "geometry_cache_memory.h"
#include "game_memory_stage_callbacks.h"

// geometry_cache_initialize creates the allocator with no pages.
s_page_cache_allocator *g_geometry_cache_physical_memory;
// The memory stage supplies the pages. Disposal clears the base address but leaves the size unchanged.
dword g_geometry_cache_memory;
long g_geometry_cache_memory_size;

enum
{
	k_geometry_cache_size = 0x700000,
	k_solo_campaign_geometry_cache_size = 0x680000
};

// Allocates pages for the geometry cache according to the game's memory stage.
// Solo campaign stages reserve half a megabyte less than co-op and shared stages.
// @retail 0x12d9f0
void __stdcall geometry_cache_memory_initialize(long stage)
{
	long size;
	long pages;
	long bytes;

	if (g_geometry_cache_physical_memory)
	{
		switch (stage)
		{
		case _game_memory_stage_online_cooperative_campaign:
		case _game_memory_stage_cooperative_campaign:
			size = k_geometry_cache_size;
			break;
		case _game_memory_stage_none:
		case _game_memory_stage_shared:
		case _game_memory_stage_online_campaign:
		case _game_memory_stage_campaign:
			size = (stage > _game_memory_stage_shared) ? k_solo_campaign_geometry_cache_size : k_geometry_cache_size;
			break;
		default:
			__assume(0);
		}

		pages = size / k_geometry_cache_page_size;
		bytes = pages * k_geometry_cache_page_size;
		g_geometry_cache_memory = (dword)physical_memory_malloc_fixed(bytes, PAGE_READWRITE);
		g_geometry_cache_memory_size = bytes;
		g_geometry_cache_physical_memory->set_page_count(pages);
		g_geometry_cache_physical_memory->choice = _page_cache_frees_greatest_age_per_page;
	}
}

// Frees all cached blocks and clears the cache's base address. Setting the page count
// to zero frees the blocks before the game releases the stage memory.
// @retail 0x12dad0
void geometry_cache_memory_dispose(void)
{
	if (g_geometry_cache_physical_memory)
	{
		g_geometry_cache_physical_memory->set_page_count(0);
		g_geometry_cache_memory = 0;
	}
}
