// @flags /O2 /GL-
// Havok (third-party physics library): destroys an object built on the
// reference object and two interfaces, and frees it when asked.
#include "query_filter_30d1b0.h"
#include "pair_filter_class.h"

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
