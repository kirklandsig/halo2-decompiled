/* The geometry cache reads blocks from map files on demand. The first call to
   geometry_cache_block_acquire that sees a completed read fixes up the block's pointers. */

#ifndef GEOMETRY_CACHE_BLOCKS_H
#define GEOMETRY_CACHE_BLOCKS_H

/* What the geometry and texture caches wait for (g_geometry_cache_wait_mode, g_texture_cache_wait_mode). */
enum e_cache_wait_mode
{
	_cache_wait_for_everything,
	_cache_wait_for_structure  /* Level geometry, its lightmap and bitmaps with cache format 3. */
};

struct s_geometry_block_info;

extern long g_geometry_cache_wait_mode;  /* e_cache_wait_mode */
/* Milliseconds at the last recovery. A new map or a requested loading wait resets it to zero. */
extern long g_geometry_cache_last_recovery_time;

/* Returns true if the block is ready to use and marks it as used. Otherwise returns false and can
   request the block. A block is linked once its pointers are fixed up. A prediction is a request
   for an optional read that geometry_cache_update tries later.
   Returns false for a null block, a nonpositive section size or a negative resource size. A linked
   block without a cache slot loses its link and returns false. For an unlinked block, queues a
   prediction if possible and returns false, even when a profile load prompts an immediate read instead. */
bool __fastcall geometry_block_touch_or_request(s_geometry_block_info *block);

/* Creates the tables for 512 cache entries and 350 pending requests and sets up the page allocator.
   The allocator gets its 4096-byte pages when geometry_cache_memory_initialize runs. */
void __fastcall geometry_cache_initialize(void);

/* Releases the tables and page allocator if present. */
void __fastcall geometry_cache_dispose(void);

/* Empties the entries and the request list and opens both for use in a new map. */
void __fastcall geometry_cache_initialize_for_new_map(void);

/* Frees every block and closes the entries and the request list until the next map. */
void __fastcall geometry_cache_dispose_from_old_map(void);

/* Waits for each of the tag's reads to finish before freeing its block. Then removes the tag's remaining
   requests without clearing their blocks' prediction flags. While the flag is set,
   geometry_block_touch_or_request skips new predictions for that block. */
void __fastcall geometry_cache_unload_tag_blocks(long tag_index);

/* Updates the geometry cache for one frame. Advances the cache clock and resets allocation
   limits, then tries predicted reads and recovery from failed loads. */
void __fastcall geometry_cache_update(void);

#endif
