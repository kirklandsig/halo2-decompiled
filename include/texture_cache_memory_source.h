/* The texture cache as a source of memory: it lends blocks through the interface of c_memory_source
   (loop_allocator.h). The voice engine's menu pool takes its memory from here (src/network_voice.cpp). */
#ifndef TEXTURE_CACHE_MEMORY_SOURCE_H
#define TEXTURE_CACHE_MEMORY_SOURCE_H
#include "base_definitions.h"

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
	virtual long allocate(long size);
	virtual void deallocate(long address);

	s_texture_cache_callbacks callbacks;
};

extern c_texture_cache_memory_source g_texture_cache_memory_source;

#endif
