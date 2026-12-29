// @flags /O2 /Ob1 /Gr /GL-
// The first three functions are the original operator delete functions for collision shapes and
// c_physlib_axis_sweep, the sweep that finds overlapping boxes. They also run if construction fails.
// The last two destroy the base classes of a collision filter without freeing its storage.
#include "base_definitions.h"
#include "globals.h"
#include "physlib_object_base.h"
#include "physlib_axis_sweep.h"
#include "physlib_collision_cleanup.h"
#include "child_transform.h"

// Releases the fixed-size block of a shape that places another shape by a transform, if construction fails.
// @retail 0x1c2480
void __cdecl physlib_child_transform_free(void *block)
{
	g_physlib_memory_allocator->release_block((long)block, sizeof(c_child_transform), k_physlib_shape_memory_tag);
}

// Releases the block allocated for c_physlib_axis_sweep if construction fails.
// Before construction, operator new writes the byte count into the whole size_and_flags word.
// @retail 0x1c24d0
void __cdecl physlib_axis_sweep_free(void *block)
{
	g_physlib_memory_allocator->release_block((long)block,
		((c_physlib_referenced_object *)block)->size_and_flags, c_physlib_axis_sweep::_physlib_memory_tag_sweep);
}

// Releases the block allocated for a collision shape if construction fails.
// The code that allocates the shape stores the byte count in the whole size_and_flags word before construction.
// @retail 0x1c2560
void __cdecl physlib_shape_block_free(void *block)
{
	g_physlib_memory_allocator->release_block((long)block,
		((c_physlib_referenced_object *)block)->size_and_flags, k_physlib_shape_memory_tag);
}

// The two interfaces of a collision filter that have destructors: the one for the children of a shape
// collection, and the one for rays against them.
class c_physlib_collection_filter
{
public:
	virtual void physlib_child_can_collide() = 0;
	virtual ~c_physlib_collection_filter() {}
};

class c_physlib_ray_collection_filter
{
public:
	virtual void physlib_ray_can_hit_child() = 0;
	virtual ~c_physlib_ray_collection_filter() {}
};

struct s_physlib_filter_base : c_physlib_object_base
{
	long body_pair_filter_vtable; // pair_object_filter has no virtual destructor.
};

class c_physlib_collision_filter_base : public s_physlib_filter_base, public c_physlib_collection_filter, public c_physlib_ray_collection_filter
{
public:
	virtual void physlib_child_can_collide() = 0;
	virtual void physlib_ray_can_hit_child() = 0;
};

// Destroys the ray collection interface, the collection interface and the reference-counted base,
// in the same order as the group filter destructors in physlib_filter_destructors.cpp.
void physlib_filter_destroy_bases(c_physlib_collision_filter_base *filter)
{
	static_cast<c_physlib_ray_collection_filter *>(filter)->c_physlib_ray_collection_filter::~c_physlib_ray_collection_filter();
	static_cast<c_physlib_collection_filter *>(filter)->c_physlib_collection_filter::~c_physlib_collection_filter();
	static_cast<c_physlib_object_base *>(filter)->c_physlib_object_base::~c_physlib_object_base();
}

// Destroys the mask filter without freeing its storage. The mask filter is c_physlib_collision_group_filter,
// which keeps a mask of allowed groups for each group. Only its base classes need work here.
void physlib_mask_filter_destroy(c_physlib_collision_filter_base *filter)
{
	physlib_filter_destroy_bases(filter);
}

// @retail 0x1c24a0 deleting c_child_transform
