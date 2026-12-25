// @flags /O2 /Gr
/* The geometry cache gets a new allocation whenever the game's memory stage changes.
   The blocks in it are managed by geometry_cache_blocks.cpp. */

#include "base_definitions.h"
#include "voice_memory.h"
#include "physical_memory.h"
#include "geometry_cache_memory.h"

s_page_cache_allocator *g_geometry_cache_physical_memory;
dword g_geometry_cache_memory;
long g_geometry_cache_memory_size;

// Allocates 4096-byte pages for the stage chosen by game_memory_select_stage.
// Stages 2 and 4 get 6.5 MiB and the others get 7 MiB. Stages 3 and 5 are for cooperative games.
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
		case 3:
		case 5:
			size = 0x700000;
			break;
		case 0:
		case 1:
		case 2:
		case 4:
			size = (stage > 1) ? 0x680000 : 0x700000;
			break;
		default:
			__assume(0);
		}

		pages = size / 4096;
		bytes = pages * 4096;
		g_geometry_cache_memory = (dword)physical_memory_malloc_fixed(bytes, PAGE_READWRITE);
		g_geometry_cache_memory_size = bytes;
		g_geometry_cache_physical_memory->set_page_count(pages);
		/* In state 2 the allocator prefers spans with fewer pages per frame since last use. */
		g_geometry_cache_physical_memory->state = 2;
	}
}

// Setting the page count to zero frees all blocks before the game releases the stage memory.
// @retail 0x12dad0
void geometry_cache_memory_dispose(void)
{
	if (g_geometry_cache_physical_memory)
	{
		g_geometry_cache_physical_memory->set_page_count(0);
		g_geometry_cache_memory = 0;
	}
}