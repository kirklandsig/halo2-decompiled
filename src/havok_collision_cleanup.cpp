// @flags /O2 /Ob1 /Gr /GL-
// Releases collision shapes, the broad phase sweep and collision filters.
#include "base_definitions.h"
#include "globals.h"
#include "havok_object_base.h"
#include "havok_axis_sweep.h"
#include "havok_collision_cleanup.h"
#include "child_transform.h"

// Frees a shape that places another shape by a transform.
// @retail 0x1c2480
void __cdecl havok_child_transform_free(void *block)
{
	g_havok_memory_allocator->release_block((long)block, sizeof(c_child_transform), k_havok_shape_memory_tag);
}

// Each allocation stores its size in bytes after its virtual table pointer.
struct s_havok_allocation_header
{
	long virtual_table;
	word allocation_size;
};

// Returns the allocation for c_havok_axis_sweep if construction fails.
// The allocator stores the block size in the object.
// @retail 0x1c24d0
void __cdecl havok_axis_sweep_free(void *block)
{
	g_havok_memory_allocator->release_block((long)block,
		((s_havok_allocation_header *)block)->allocation_size, c_havok_axis_sweep::_havok_memory_tag_sweep);
}

// Returns a collision shape's allocation if construction fails.
// The allocator stores the block size in the object.
// @retail 0x1c2560
void __cdecl havok_shape_block_free(void *block)
{
	g_havok_memory_allocator->release_block((long)block,
		((s_havok_allocation_header *)block)->allocation_size, k_havok_shape_memory_tag);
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

// Destroys the mask filter without freeing its storage.
void havok_mask_filter_destroy(c_havok_collision_filter_base *filter)
{
	havok_filter_destroy_bases(filter);
}

// @retail 0x1c24a0 deleting c_child_transform
