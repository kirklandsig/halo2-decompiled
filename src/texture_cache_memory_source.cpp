// @flags /O2 /arch:SSE /Gr
/* Lends blocks of the texture cache's memory to code that expects a memory source, like the voice engine. */
#include "base_definitions.h"
#include <xtl.h>
#include "timing_counters_and_fixups.h"
#include "physical_memory.h"
#include "texture_cache_allocation_retry.h"
#include "texture_cache_memory_source.h"

void texture_cache_take_back_block(long a);

c_resource_lock g_texture_cache_memory_source;

// Borrows handle bytes and returns the address or 0. Only after 30 cache updates does a failed attempt
// check whether 0.1 seconds have passed since the first attempt.
// @retail 0x18f260
long c_resource_lock::method0(long handle)
{
	return texture_cache_borrow_with_timeout(handle, 0, this->key.a, this->key.b, 30, 0.1f);
}

// @retail 0x18f350
void c_resource_lock::method1(long block)
{
	texture_cache_take_back_block(block);
}