/* Voice mail in the menus borrows its pool from the texture cache through this class. network_voice.cpp casts
   the object to c_memory_source from loop_allocator.h, which is not its base class. Calls to allocate and
   release there reach allocate and deallocate here by their place in the virtual table, so the two methods
   must stay in this order. Addresses travel as longs here. */

#ifndef TEXTURE_CACHE_MEMORY_SOURCE_H
#define TEXTURE_CACHE_MEMORY_SOURCE_H

#include "base_definitions.h"

/* Addresses of the callbacks the cache runs each frame and when it empties. */
struct s_texture_cache_callbacks
{
	long update;
	long release;
};

/* Both callbacks stay zero for blocks lent through this memory source. */
class c_texture_cache_memory_source
{
public:
	c_texture_cache_memory_source()
	{
		callbacks.update = 0;
		callbacks.release = 0;
	}

	/* Borrow size bytes and return their address or zero on failure.
	   The first 30 failures each update the cache and retry. Later failures check the
	   0.1 second deadline measured from the first attempt. */
	virtual long allocate(long size);

	/* Give the block at address back to the texture cache before the cache empties. */
	virtual void deallocate(long address);

	s_texture_cache_callbacks callbacks;
};

extern c_texture_cache_memory_source g_texture_cache_memory_source;

#endif
