// @flags /O2 /arch:SSE /Gr
/* The voice mail menu borrows its whole pool from the texture cache through this memory source.
   The menu must return the pool before the cache empties. The cache calls each borrower's release callback
   without checking for null, and this memory source has none. */
#include "texture_cache_allocation_retry.h"
#include "texture_cache_memory_source.h"
#include "texture_cache_bitmaps.h"

c_texture_cache_memory_source g_texture_cache_memory_source;

// Borrows a block from the texture cache and returns its address or zero.
// The short retry period runs from the first attempt, including time spent updating the cache.
// @retail 0x18f260
long c_texture_cache_memory_source::allocate(long size)
{
	return texture_cache_borrow_with_timeout(size, 0, this->callbacks.update, this->callbacks.release,
		k_texture_loan_short_updates, k_texture_loan_short_seconds);
}

// @retail 0x18f350
void c_texture_cache_memory_source::deallocate(long address)
{
	texture_cache_take_back_block(address);
}
