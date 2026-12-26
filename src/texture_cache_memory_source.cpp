// @flags /O2 /arch:SSE /Gr
/* The voice mail menu borrows its whole pool from the texture cache through this memory source.
   It returns the pool itself before the cache is emptied, since both loan callbacks are null. */
#include <xtl.h>
#include "texture_cache_allocation_retry.h"
#include "texture_cache_memory_source.h"
#include "texture_cache_bitmaps.h"

c_texture_cache_memory_source g_texture_cache_memory_source;

// Returns the address of the borrowed block or zero. Only after 30 cache updates does a failed attempt
// check whether 0.1 seconds have passed since the first attempt.
// @retail 0x18f260
long c_texture_cache_memory_source::allocate(long size)
{
	return texture_cache_borrow_with_timeout(size, 0, this->callbacks.update, this->callbacks.release, 30, 0.1f);
}

// @retail 0x18f350
void c_texture_cache_memory_source::deallocate(long address)
{
	texture_cache_take_back_block(address);
}