// @flags /O2 /Ob1 /Gr /GL-
// The first three functions are the original operator delete functions for collision shapes and
// c_havok_axis_sweep, the sweep that finds overlapping boxes. They also run if construction fails.
// The last two destroy the base classes of a collision filter without freeing its storage.
#include "base_definitions.h"
#include "globals.h"
#include "havok_object_base.h"
#include "havok_axis_sweep.h"
#include "havok_collision_cleanup.h"
#include "child_transform.h"

// Releases the fixed-size block of a shape that places another shape by a transform, if construction fails.
// @retail 0x1c2480
void __cdecl havok_child_transform_free(void *block)
{
	g_havok_memory_allocator->release_block((long)block, sizeof(c_child_transform), k_havok_shape_memory_tag);
}

// Releases the block allocated for c_havok_axis_sweep if construction fails.
// Before construction, operator new writes the byte count into the whole size_and_flags word.
// @retail 0x1c24d0
void __cdecl havok_axis_sweep_free(void *block)
{
	g_havok_memory_allocator->release_block((long)block,
		((c_havok_referenced_object *)block)->size_and_flags, c_havok_axis_sweep::_havok_memory_tag_sweep);
}

// Releases the block allocated for a collision shape if construction fails.
// The code that allocates the shape stores the byte count in the whole size_and_flags word before construction.
// @retail 0x1c2560
void __cdecl havok_shape_block_free(void *block)
{
	g_havok_memory_allocator->release_block((long)block,
		((c_havok_referenced_object *)block)->size_and_flags, k_havok_shape_memory_tag);
}

// The two interfaces of a collision filter that have destructors: the one for the children of a shape
// collection, and the one for rays against them.
class c_havok_collection_filter
{
public:
	virtual void havok_child_can_collide() = 0;
	virtual ~c_havok_collection_filter() {}
};

class c_havok_ray_collection_filter
{
public:
	virtual void havok_ray_can_hit_child() = 0;
	virtual ~c_havok_ray_collection_filter() {}
};

struct s_havok_filter_base : c_havok_object_base
{
	long body_pair_filter_vtable; // pair_object_filter has no virtual destructor.
};

class c_havok_collision_filter_base : public s_havok_filter_base, public c_havok_collection_filter, public c_havok_ray_collection_filter
{
public:
	virtual void havok_child_can_collide() = 0;
	virtual void havok_ray_can_hit_child() = 0;
};

// Destroys the ray collection interface, the collection interface and the reference-counted base,
// in the same order as the group filter destructors in havok_filter_destructors.cpp.
void havok_filter_destroy_bases(c_havok_collision_filter_base *filter)
{
	static_cast<c_havok_ray_collection_filter *>(filter)->c_havok_ray_collection_filter::~c_havok_ray_collection_filter();
	static_cast<c_havok_collection_filter *>(filter)->c_havok_collection_filter::~c_havok_collection_filter();
	static_cast<c_havok_object_base *>(filter)->c_havok_object_base::~c_havok_object_base();
}

// Destroys the mask filter without freeing its storage. The mask filter is c_havok_collision_group_filter,
// which keeps a mask of allowed groups for each group. Only its base classes need work here.
void havok_mask_filter_destroy(c_havok_collision_filter_base *filter)
{
	havok_filter_destroy_bases(filter);
}

// @retail 0x1c24a0 deleting c_child_transform
