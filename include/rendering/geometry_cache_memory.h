/* The geometry cache gets a new allocation whenever the game's memory stage changes. */

#ifndef GEOMETRY_CACHE_MEMORY_H
#define GEOMETRY_CACHE_MEMORY_H

#include "base_definitions.h"

enum
{
	k_geometry_cache_page_shift = 0xc,
	k_geometry_cache_page_size = 1 << k_geometry_cache_page_shift
};

struct s_page_cache_allocator;

/* geometry_cache_initialize creates this allocator with no pages.
   geometry_cache_memory_initialize supplies the pages for the current memory stage. */
extern s_page_cache_allocator *g_geometry_cache_physical_memory;
extern dword g_geometry_cache_memory;  /* Base address of the pages, zero after disposal. */

/* Reserves memory for the geometry cache if its allocator exists. stage is an e_game_memory_stage
   (game_memory_stage_callbacks.h), the division of memory for one kind of game. Solo campaign stages
   get 6.5 MiB. Other stages, including co-op, get 7 MiB. */
void __stdcall geometry_cache_memory_initialize(long stage);

/* Frees all cached blocks and clears the cache's base address. Setting the page count
   to zero frees the blocks before the game releases the stage memory. */
void __fastcall geometry_cache_memory_dispose(void);

#endif
