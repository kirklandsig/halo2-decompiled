/* The texture cache as a source of memory: it lends blocks through the interface of c_memory_source
   (loop_allocator.h). The voice engine's menu pool takes its memory from here (src/network_voice.cpp). */
#ifndef TEXTURE_CACHE_MEMORY_SOURCE_H
#define TEXTURE_CACHE_MEMORY_SOURCE_H
#include "base_definitions.h"

struct s_key
{
	long a;
	long b;
};

/* method0 lends a block of the given size and method1 takes it back. key holds the update and release
   callbacks for the blocks, which stay 0. */
class c_resource_lock
{
public:
	c_resource_lock()
	{
		key.a = 0;
		key.b = 0;
	}
	virtual long method0(long handle);
	virtual void method1(long block);

	s_key key;
};

extern c_resource_lock g_texture_cache_memory_source;

#endif
