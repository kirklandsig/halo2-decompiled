// @flags /O2 /GL-
// Havok (third-party physics library): destroys an object built on the
// reference object and two interfaces, and frees it when asked.
#include "havok_default_filter.h"
#include "pair_filter_class.h"

class c_havok_collision_filter_bases;
void __fastcall havok_collision_filter_destroy_bases(c_havok_collision_filter_bases *object);

// During construction these subobjects use the collection-query interfaces.
c_havok_default_collision_filter *c_havok_collection_collision_filter::havok_default_filter_destroy(unsigned int flags)
{
	pair_collection_filter *part = (pair_collection_filter *)this;
	part->pair_collection_filter::~pair_collection_filter();
	if (flags & 1)
	{
		::operator delete(part);
	}
	return (c_havok_default_collision_filter *)part;
}

c_havok_default_collision_filter *c_havok_ray_child_filter::havok_default_filter_destroy(unsigned int flags)
{
	pair_ray_collection_filter *part = (pair_ray_collection_filter *)this;
	part->pair_ray_collection_filter::~pair_ray_collection_filter();
	if (flags & 1)
	{
		::operator delete(part);
	}
	return (c_havok_default_collision_filter *)part;
}

#if GAME_BUILD
#include "havok_type_descriptor.h"
/* The four slots havok_default_filter.h declares for the whole game (retail's table 0x4138dc): the shared functions of
   every reference-counted object, and the filter's own descriptor, which start-up (0x379690) builds. Nothing in the
   game asks a descriptor to create a filter, so its operations are left out. */
struct s_havok_filter_class;
extern s_havok_filter_class g_havok_filter_type;
c_havok_type_descriptor g_havok_default_filter_type(0, (long)&g_havok_filter_type, 0, 1, 0, 0, 0, 0);

unsigned int c_havok_filter_reference_base::v1(char *buffer, unsigned int size)
{
	return ((c_a *)(void *)this)->c_a::v1(buffer, size);
}

void c_havok_filter_reference_base::v2(char const *name)
{
	((c_a *)(void *)this)->c_a::v2(name);
}

void *c_havok_filter_reference_base::v3()
{
	return &g_havok_default_filter_type;
}
#endif

// through the interfaces at 0xc and 0x10
// @retail 0x30d230 adjustor c_havok_default_collision_filter::havok_default_filter_destroy 0xc
// @retail 0x30d240 adjustor c_havok_default_collision_filter::havok_default_filter_destroy 0x10

// Destroys the default collision filter and frees its storage when requested.
// @retail 0x30d250
c_havok_default_collision_filter *c_havok_default_collision_filter::havok_default_filter_destroy(unsigned int flags)
{
	havok_collision_filter_destroy_bases((c_havok_collision_filter_bases *)this);
	if (flags & 1)
	{
		g_havok_block_allocator->release_block(this, memory_size, 0x22);
	}
	return this;
}
