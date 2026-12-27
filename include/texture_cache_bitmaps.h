/* The texture cache loads the map's bitmaps as the renderer asks for them (texture_cache_bitmap_fetch_texture)
   and lends parts of its memory to movies, physics, saved games and network transfers
   (texture_cache_borrow_memory). */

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

/* Create 512 entries shared by bitmap levels and borrowed blocks, and a separate pool of 200 requests.
   The cache has no memory for pixels yet. */
void __fastcall texture_cache_initialize(void);

/* Release the level pool and page allocator. The request pool remains allocated. */
void __fastcall texture_cache_dispose(void);

/* Gives the cache all the physical memory that is left in the current stage. */
void __fastcall texture_cache_initialize_for_new_map(void);

/* Clears the texture that each cached bitmap remembers and restarts the frame count. */
void __fastcall texture_cache_forget_recent_textures(void);

/* Request a bitmap ahead of use and return true if the request pool is open and the full-size read
   has finished. Even a short read counts. Mark an existing full-size block as used. Otherwise queue
   the bitmap if it has no pending request and there is room. A closed request pool returns false. */
bool __fastcall texture_cache_bitmap_request(s_bitmap_data *bitmap);

/* Remove the request and levels of a cached bitmap. Ignore other bitmaps. A pinned level makes the call
   wait until the map closes. */
void __fastcall texture_cache_bitmap_unload(s_bitmap_data *bitmap);

/* Lend size bytes and return a 4 KB aligned address, or zero on failure.
   The optional update and release callbacks both have the signature
   void __stdcall callback(void *address, long user_data).
   The cache passes the borrowed address and user_data to each callback.
   Release must return the block. Without it the borrower must return the block before the cache empties. */
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release);

/* Set g_texture_cache_map_is_closing so pinned levels can be freed, empty the cache and close
   both record pools. The page allocator is left with zero pages. */
void __fastcall texture_cache_dispose_from_old_map(void);

/* The map loader and the texture cache restart the frame count at the same index. */
enum { k_texture_cache_initial_frame_index = 4 };

// Short loans update the cache this many times before checking the deadline.
enum { k_texture_loan_short_updates = 30 };
#define k_texture_loan_short_seconds 0.1f

/* Allocate memory for the map's shared pixels, read them and wait for the read to finish.
   Skip this work if the map has no shared pixels. They stand in for missing levels. */
void __fastcall texture_cache_load_shared_data(void);

/* Borrow size bytes as in texture_cache_borrow_memory, retrying according to e_texture_loan_patience.
   Return the borrowed address or zero on failure, nonpositive size or an empty page pool. */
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

/* Returns the bitmap's texture at the size that suits bias. The flags in bitmap_texture_fetch.h
   control loading and waiting. Waiting for a read requires the load flag.
   With dynamic scaling, the bitmap and cache biases are added to bias. Adjusted values of 1 and 2
   allow half and quarter size respectively.
   When reduced sizes are allowed, shared pixels take precedence if the cache prefers them for this
   format or the original bias reaches the bitmap's minimum_scale. An available shared texture
   cancels the wait unless the bitmap says to keep waiting. A three-frame countdown can override
   this choice for all loads or just those with cache format 3 when the game waits for the map
   structure. These loads wait only on the last frame of the countdown.
   A full-size-only miss returns NULL. On other misses try the smallest resident level, then shared
   pixels, then a placeholder if still waiting or NULL. Uncached bitmaps supply their own texture. */
D3DTexture *__fastcall texture_cache_bitmap_fetch_texture(s_bitmap_data *bitmap, dword flags, real bias);

#endif
