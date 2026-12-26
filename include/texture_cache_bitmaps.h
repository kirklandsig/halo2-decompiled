/* Allocating bitmap textures and lending memory from the texture cache. */

#ifndef TEXTURE_CACHE_BITMAPS_H
#define TEXTURE_CACHE_BITMAPS_H

#include "base_definitions.h"
#include <xtl.h>

/* The short and long waits test elapsed time only after the given number of cache updates. */
enum e_texture_loan_patience
{
	_texture_loan_try_once = 0,
	_texture_loan_wait_shortly = 1,  /* 30 updates of the cache and a tenth of a second */
	_texture_loan_wait_long = 2,  /* 90 updates and a second */
};

struct s_bitmap_data;

extern bool g_texture_cache_map_is_closing;

/* Creates the cache with room for 512 levels and 200 requests, but without any memory for pixels. */
void __fastcall texture_cache_initialize(void);

/* Release the level pool and page allocator. The request pool remains allocated. */
void __fastcall texture_cache_dispose(void);

/* Gives the cache all the physical memory that is left in the current stage. */
void __fastcall texture_cache_initialize_for_new_map(void);

/* Clears the texture that each cached bitmap remembers and restarts the frame count. */
void __fastcall texture_cache_forget_recent_textures(void);

/* Mark the full-size level used, or queue one request if there is room and no block yet.
   Return true only for a resident full-size level. A closed request pool returns false. */
bool __fastcall texture_cache_bitmap_request(s_bitmap_data *bitmap);

/* Remove the request and levels of a cached bitmap. Ignore other bitmaps. */
void __fastcall texture_cache_bitmap_unload(s_bitmap_data *bitmap);

/* Lend size bytes and return a 4 KB aligned address, or zero on failure. The optional update and release
   callbacks receive that address and user_data. Release must return the block. Without it the borrower
   must return the block before the cache empties. */
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release);

/* Empties the cache and gives up its memory. g_texture_cache_map_is_closing frees the levels that are
   otherwise kept. */
void __fastcall texture_cache_dispose_from_old_map(void);

// Short loans update the cache this many times before checking the deadline.
enum { k_texture_loan_short_updates = 30 };
#define k_texture_loan_short_seconds 0.1f

/* Wait for the map's shared pixels, if present. They stand in for missing levels. */
void __fastcall texture_cache_load_shared_data(void);

/* Retry according to e_texture_loan_patience. Return zero for nonpositive size or an empty page pool. */
long __fastcall texture_cache_borrow_memory_with_timeout(
	long patience, long size, long user_data, long update, long release);

/* Restores write combining and removes the loan from the list before freeing its cache block. */
void __fastcall texture_cache_take_back_block(long address);

/* Waits for available levels and pins them until the map closes. Skips reduced levels of 1 KB or less.
   Returns false if any allocation fails, leaving successful allocations pinned. */
bool __fastcall texture_cache_bitmap_load_and_pin(s_bitmap_data *bitmap);

/* The flags in bitmap_texture_fetch.h control loading and waiting. Each step of bias halves the size.
   A full-size-only miss returns NULL. Otherwise a miss can use another resident level, shared pixels
   or a placeholder while waiting. Uncached bitmaps supply their own texture. */
D3DTexture *__fastcall texture_cache_bitmap_fetch_texture(s_bitmap_data *bitmap, dword flags, real bias);

#endif
