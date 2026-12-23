// @flags /O2 /GL-
// Havok (third-party physics library): destroys an object built on the
// reference object and two interfaces, and frees it when asked.
#include "query_filter_30d1b0.h"
#include "pair_filter_class.h"
#if GAME_BUILD
#include "eight_values_2d96c0.h"
#endif

class class_30d280;
void __fastcall function_30d280(class_30d280 *object);

// During construction these subobjects use the collection-query interfaces.
listeners_30d1b0 *listener_b_30d1b0::function_30d250(unsigned int flags)
{
	pair_collection_filter *part = (pair_collection_filter *)this;
	part->pair_collection_filter::~pair_collection_filter();
	if (flags & 1)
	{
		::operator delete(part);
	}
	return (listeners_30d1b0 *)part;
}

listeners_30d1b0 *listener_c_30d1b0::function_30d250(unsigned int flags)
{
	pair_ray_collection_filter *part = (pair_ray_collection_filter *)this;
	part->pair_ray_collection_filter::~pair_ray_collection_filter();
	if (flags & 1)
	{
		::operator delete(part);
	}
	return (listeners_30d1b0 *)part;
}

#if GAME_BUILD
/* The four slots after the filter's destructor (retail's table 0x4138dc): the shared functions of every
   reference-counted object, and the filter's own descriptor, which start-up (0x379690) builds. Nothing in the game asks
   a descriptor to create a filter, so its operations are left out. */
struct object_48057c;
extern object_48057c g_48057c;
eight_values_2d96c0 g_484b4c(0, (long)&g_48057c, 0, 1, 0, 0, 0, 0);

unsigned int part_a_30d250::v1(char *buffer, unsigned int size)
{
	return ((c_a *)(void *)this)->c_a::v1(buffer, size);
}

void part_a_30d250::v2(char const *name)
{
	((c_a *)(void *)this)->c_a::v2(name);
}

void *part_a_30d250::v3()
{
	return &g_484b4c;
}
#endif

// through the interfaces at 0xc and 0x10
// @retail 0x30d230 adjustor listeners_30d1b0::function_30d250 0xc
// @retail 0x30d240 adjustor listeners_30d1b0::function_30d250 0x10

// @retail 0x30d250
listeners_30d1b0 *listeners_30d1b0::function_30d250(unsigned int flags)
{
	function_30d280((class_30d280 *)this);
	if (flags & 1)
	{
		g_memory_2d88a0->release_block(this, memory_size, 0x22);
	}
	return this;
}
