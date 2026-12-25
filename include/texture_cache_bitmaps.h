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
long __fastcall texture_cache_borrow_memory_with_timeout(
	long type, long size, long user_data, long update, long release);

/* Restores write combining and removes the loan from the list before freeing its cache block. */
void __fastcall texture_cache_take_back_block(long address);

/* Waits for available levels and pins them until the map closes. Skips reduced levels of 1 KB or less.
   Returns false if any allocation fails, leaving successful allocations pinned. */
bool __fastcall texture_cache_bitmap_load_and_pin(s_bitmap_data *bitmap);

/* Flag 2 requests a read and flag 1 asks to wait for it. */
D3DTexture *__fastcall texture_cache_bitmap_fetch_texture(s_bitmap_data *bitmap, dword flags, real bias);

extern bool g_texture_cache_map_is_closing;

#endif
