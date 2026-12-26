/* The voice menu pool borrows texture memory through the allocation interface in loop_allocator.h. */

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

	/* Borrow size bytes. The first 30 failures each update the cache and retry. Later failures
	   check the 0.1 second deadline measured from the first attempt. Return zero on failure. */
	virtual long allocate(long size);

	/* Return a borrowed address before the cache empties. */
	virtual void deallocate(long address);

	s_texture_cache_callbacks callbacks;
};

extern c_texture_cache_memory_source g_texture_cache_memory_source;

#endif
