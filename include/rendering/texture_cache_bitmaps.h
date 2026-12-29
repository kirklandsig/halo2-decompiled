/* The texture cache loads the map's bitmaps as the renderer asks for them (texture_cache_bitmap_fetch_texture)
   and lends parts of its memory to movies, physics, saved games and network transfers
   (texture_cache_borrow_memory). It holds a bitmap as up to three levels: full, half and quarter size.
   Shared pixels are small versions of the map's bitmaps that stay in memory and stand in for missing levels. */

#ifndef TEXTURE_CACHE_BITMAPS_H
#define TEXTURE_CACHE_BITMAPS_H

#include "base_definitions.h"
#include <xtl.h>

/* How long texture_cache_borrow_memory_with_timeout keeps trying. The short and long waits measure time
   from the first attempt, including the cache updates. Each update earns another attempt before the
   first deadline check. */
enum e_texture_loan_patience
{
	_texture_loan_try_once = 0,
	_texture_loan_wait_shortly = 1,  /* 30 updates of the cache and a tenth of a second */
	_texture_loan_wait_long = 2,  /* 90 updates and a second */
};

struct s_bitmap_data;

extern bool g_texture_cache_map_is_closing;

/* Creates the cache with a pool of 512 entries, one for each bitmap level or lent block, and a pool of
   200 requests. The memory for pixels comes with each map (texture_cache_initialize_for_new_map). */
void __fastcall texture_cache_initialize(void);

/* Frees the pool of entries and the page allocator. The pool of requests remains allocated. */
void __fastcall texture_cache_dispose(void);

/* Gives the cache all whole 4 KB pages that are left in the current stage of physical memory
   (physical_memory_stages.h). Opens the pools of entries and requests for the new map, both empty. */
void __fastcall texture_cache_initialize_for_new_map(void);

/* Restarts the frame count. While the pool of entries is open, also clears the texture, base address
   and last valid frame that each cached bitmap remembers. */
void __fastcall texture_cache_forget_recent_textures(void);

/* Requests a bitmap ahead of use. Returns true once the read of its full size has finished, even if short.
   Marks a full-size block that exists, even one still loading, as used. Without one, queues a request
   if none is pending and the pool has room. While the pool of requests is closed, between maps, does
   nothing and returns false. */
bool __fastcall texture_cache_bitmap_request(s_bitmap_data *bitmap);

/* Removes the request and levels of a cached bitmap and takes the bitmap out of the cache. Later fetches
   return its texture field and load nothing. Ignores other bitmaps. A pinned level makes the call
   wait until the map closes. */
void __fastcall texture_cache_bitmap_unload(s_bitmap_data *bitmap);

/* Lend size bytes and return a 4 KB aligned address, or zero on failure.
   The optional update and release callbacks both have the signature
   void __stdcall callback(void *address, long user_data).
   The cache passes the borrowed address and user_data to each callback.
   It calls update at every cache update, and release when it empties at the end of a map.
   Release must return the block. Without it the borrower must return the block before the cache empties. */
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release);

/* Empties the cache at the end of a map, closes both pools and takes all pages from the page allocator.
   Sets g_texture_cache_map_is_closing so that pinned levels can be freed too. */
void __fastcall texture_cache_dispose_from_old_map(void);

/* The map loader and the texture cache restart the frame count at the same index. */
enum { k_texture_cache_initial_frame_index = 4 };

// With the short wait, this many failed attempts each update the cache and earn another attempt. Only later
// failures check the time. The numbers of the long wait are in texture_cache_allocation_retry.h.
enum { k_texture_loan_short_updates = 30 };
#define k_texture_loan_short_seconds 0.1f

/* Allocate memory for the map's shared pixels, read them and wait for the read to finish.
   Skip this work if the map has no shared pixels. They stand in for missing levels. */
void __fastcall texture_cache_load_shared_data(void);

/* Borrows size bytes as in texture_cache_borrow_memory, retrying as long as patience, an
   e_texture_loan_patience, allows. Returns the borrowed address, or zero if no room came free.
   A nonpositive size, or a cache that owns no pages, gives zero without an attempt. The cache has pages from
   texture_cache_initialize_for_new_map to texture_cache_dispose_from_old_map, which can also be while
   only the interface runs and no map is loaded. */
long __fastcall texture_cache_borrow_memory_with_timeout(
	long patience, long size, long user_data, long update, long release);

/* Takes back a block given the address returned by texture_cache_borrow_memory
   or texture_cache_borrow_memory_with_timeout. */
void __fastcall texture_cache_take_back_block(long address);

/* Loads and pins the bitmap's eligible levels and returns true if every one has a cache block.
   A level needs a file location and a nonzero size. Reduced levels must exceed 1 KB.
   Waits for the reads and keeps the levels pinned until the map closes.
   If any allocation fails, returns false and leaves successful allocations pinned. */
bool __fastcall texture_cache_bitmap_load_and_pin(s_bitmap_data *bitmap);

/* Returns the bitmap's texture, loading it and waiting for the read as the k_bitmap_fetch_ flags in
   bitmap_texture_fetch.h allow. Waiting for a read requires the load flag.
   An uncached bitmap returns its own texture without loading or waiting.

   bias counts halvings: below 1 asks for full size, from 1 for half and from 2 for quarter size. While dynamic
   scaling is on, the bitmap's own bias and the cache's are added. A level that the map lacks and a reduced
   level of 1 KB or less give way to the next larger one.

   With the full-size flag, a miss returns NULL. Without it, shared pixels come first if the original bias
   before adjustments reaches the bitmap's minimum_scale or the cache prefers them for this format.
   On a miss the smallest level in memory
   takes the place of the wanted one, then shared pixels, then a placeholder if the fetch was to wait, even
   without the load flag. Otherwise the result is NULL.

   While g_texture_cache_wait_frame_count counts down, for example after a change of level part, the loads it
   covers become urgent, and only its last frame waits for them, whatever the wait flag says. Fetches with
   the full-size flag are not affected. */
D3DTexture *__fastcall texture_cache_bitmap_fetch_texture(s_bitmap_data *bitmap, dword flags, real bias);

#endif
