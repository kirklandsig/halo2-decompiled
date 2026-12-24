#ifndef TEXTURE_CACHE_MEMORY_SOURCE_H
#define TEXTURE_CACHE_MEMORY_SOURCE_H

#include "base_definitions.h"

struct s_key
{
	long a;
	long b;
};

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
