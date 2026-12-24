// @flags /O2 /Gr
#include "base_definitions.h"
#include "voice_memory.h"
#include "physical_memory.h"

s_physical_object *g_geometry_cache_physical_memory;
dword g_geometry_cache_memory;
long g_geometry_cache_memory_size;

// Takes the memory of the geometry cache for a kind of game and shares it out in pages.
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
		g_geometry_cache_physical_memory->state = 2;
	}
}

// Takes all pages from the geometry cache and forgets its memory.
// @retail 0x12dad0
void geometry_cache_memory_dispose(void)
{
	if (g_geometry_cache_physical_memory)
	{
		g_geometry_cache_physical_memory->set_page_count(0);
		g_geometry_cache_memory = 0;
	}
}