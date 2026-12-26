/* Allocating bitmap textures and lending memory from the texture cache. */

#ifndef TEXTURE_CACHE_BITMAPS_H
#define TEXTURE_CACHE_BITMAPS_H

#include "base_definitions.h"
#include <xtl.h>

struct s_bitmap_data;

/* Creates the cache with room for 512 levels and 200 requests, but without any memory for pixels. */
void __fastcall texture_cache_initialize(void);

void __fastcall texture_cache_dispose(void);

/* Gives the cache all the physical memory that is left in the current stage. */
void __fastcall texture_cache_initialize_for_new_map(void);

/* Clears the texture that each cached bitmap remembers and restarts the frame count. */
void __fastcall texture_cache_forget_recent_textures(void);

/* Asks for a bitmap ahead of its use. A full size in the cache is marked as used, otherwise the bitmap is
   added to the requests. Returns true if the full size is loaded. */
bool __fastcall texture_cache_bitmap_request(s_bitmap_data *bitmap);

/* Removes a bitmap from the cache: its request and its levels. */
void __fastcall texture_cache_bitmap_unload(s_bitmap_data *bitmap);

/* Lends out size bytes of the cache's memory and returns the address, which is a multiple of 4 KB, or 0. */
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release);

/* Empties the cache and gives up its memory. g_texture_cache_map_is_closing frees the levels that are
   otherwise kept. */
void __fastcall texture_cache_dispose_from_old_map(void);

void __fastcall texture_cache_load_shared_data(void);

// Short loans update the cache this many times before checking the deadline.
enum { k_texture_loan_short_updates = 30 };
#define k_texture_loan_short_seconds 0.1f

/* How long a borrower waits for memory */
enum e_texture_loan_patience
{
	_texture_loan_try_once = 0,
	_texture_loan_wait_shortly = 1,  /* 30 updates of the cache and a tenth of a second */
	_texture_loan_wait_long = 2,  /* 90 updates and a second */
};

/* Like texture_cache_borrow_memory, but it can wait for the memory. patience is an e_texture_loan_patience. */
long __fastcall texture_cache_borrow_memory_with_timeout(
	long patience, long size, long user_data, long update, long release);

/* Restores write combining and removes the loan from the list before freeing its cache block. */
void __fastcall texture_cache_take_back_block(long address);

/* Waits for available levels and pins them until the map closes. Skips reduced levels of 1 KB or less.
   Returns false if any allocation fails, leaving successful allocations pinned. */
bool __fastcall texture_cache_bitmap_load_and_pin(s_bitmap_data *bitmap);

/* Returns the texture of a bitmap or, while it is loading, the best other one. flags are the k_bitmap_fetch_*_flag
   of bitmap_texture_fetch.h, and a higher bias asks for a smaller size. */
D3DTexture *__fastcall texture_cache_bitmap_fetch_texture(s_bitmap_data *bitmap, dword flags, real bias);

extern bool g_texture_cache_map_is_closing;

#endif
