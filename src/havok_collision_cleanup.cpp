// @flags /O2 /Ob1 /Gr /GL-
// Releases collision shapes, the broad phase sweep and collision filters.
#include "base_definitions.h"
#include "globals.h"
#include "havok_object_base.h"
#include "havok_collision_cleanup.h"
#include "child_transform.h"

enum
{
	_havok_memory_tag_broad_phase = 0x1c,
	_havok_memory_tag_shape = 0x22
};

// Frees a shape that places another shape by a transform.
// @retail 0x1c2480
void __cdecl havok_child_transform_free(void *block)
{
	g_havok_memory_allocator->release_block((long)block, sizeof(c_child_transform), _havok_memory_tag_shape);
}

// The sweep and variable-sized shapes store their allocation size in bytes after the virtual table pointer.
struct s_havok_allocation_header
{
	long field_0;
	word allocation_size;
};

// Frees the three-axis sweep (c_havok_axis_sweep) with the size it keeps.
// @retail 0x1c24d0
void __cdecl havok_axis_sweep_free(void *block)
{
	g_havok_memory_allocator->release_block((long)block,
		((s_havok_allocation_header *)block)->allocation_size, _havok_memory_tag_broad_phase);
}

// Frees a collision shape with the size it keeps.
// @retail 0x1c2560
void __cdecl havok_shape_block_free(void *block)
{
	g_havok_memory_allocator->release_block((long)block,
		((s_havok_allocation_header *)block)->allocation_size, _havok_memory_tag_shape);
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
	long field_8;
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

void havok_mask_filter_destroy(c_havok_collision_filter_base *filter)
{
	havok_filter_destroy_bases(filter);
}

// @retail 0x1c24a0 deleting c_child_transform
