/* The geometry cache reads blocks from map files on demand and fixes up their pointers after each read. */

#ifndef GEOMETRY_CACHE_BLOCKS_H
#define GEOMETRY_CACHE_BLOCKS_H

struct s_geometry_block_info;

/* What the geometry and texture caches wait for (g_geometry_cache_wait_mode, g_texture_cache_wait_mode). */
enum e_cache_wait_mode
{
	_cache_wait_for_everything,
	_cache_wait_for_structure
};

/* Returns true only for a block already linked and still in the cache. */
bool __fastcall geometry_block_touch_or_request(s_geometry_block_info *block);

/* The cache holds 512 entries and 350 pending requests. The allocator gets its 4096-byte pages when
   geometry_cache_memory_initialize runs. */
void __fastcall geometry_cache_initialize(void);

void __fastcall geometry_cache_dispose(void);

/* Empties the entries and the request list and opens both for use in a new map. */
void __fastcall geometry_cache_initialize_for_new_map(void);

/* Frees every block and closes the entries and the request list until the next map. */
void __fastcall geometry_cache_dispose_from_old_map(void);

/* Unloads one tag's cached blocks, including reads in progress. The second pass removes remaining requests
   for the tag without clearing bit 2 on those blocks. */
void __fastcall geometry_cache_unload_tag_blocks(long tag_index);

/* Each frame advances the cache clock and resets allocation limits before predicted reads and recovery
   from failed loads. */
void __fastcall geometry_cache_update(void);

extern long g_geometry_cache_wait_mode;
extern long g_geometry_cache_last_recovery_time;

#endif
