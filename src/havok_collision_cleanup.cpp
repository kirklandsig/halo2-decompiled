// @flags /O2 /Ob1 /Gr /GL-
// Havok (third-party physics library): freeing shapes and the broad phase's sweep, taking down collision
// filters, and dropping the shape and the body of the level. The allocator's function that takes memory back
// is named allocate here; it gets the block, its size and its category.
#include "base_definitions.h"
#include "globals.h"
#include "havok_bsp_surface_keys.h"

// Frees a shape that places another shape by a transform. Its size is always 0x50.
// @retail 0x1c2480
void __cdecl havok_child_transform_free(void *block)
{
	g_havok_memory_allocator->allocate((long)block, 0x50, 0x22);
}

// the start of an allocated object, which keeps its own size
struct s_havok_allocation_header
{
	long field_0;
	word allocation_size;
};

// Frees the three-axis sweep (c_havok_axis_sweep) with the size it keeps.
// @retail 0x1c24d0
void __cdecl havok_axis_sweep_free(void *block)
{
	g_havok_memory_allocator->allocate((long)block, ((s_havok_allocation_header *)block)->allocation_size, 0x1c);
}

// Frees a collision shape with the size it keeps.
// @retail 0x1c2560
void __cdecl havok_shape_block_free(void *block)
{
	g_havok_memory_allocator->allocate((long)block, ((s_havok_allocation_header *)block)->allocation_size, 0x22);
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

struct s_havok_filter_base : c_a
{
	long field_8;
};

class c_havok_collision_filter_base : public s_havok_filter_base, public c_havok_collection_filter, public c_havok_ray_collection_filter
{
public:
	virtual void havok_child_can_collide() = 0;
	virtual void havok_ray_can_hit_child() = 0;
};

// Destroys the bases of a filter, the last one first. The original's destructors that do this are the ones
// of pair_filter_base and c_havok_collision_group_filter in havok_filter_destructors.cpp.
void havok_filter_destroy_bases(c_havok_collision_filter_base *filter)
{
	static_cast<c_havok_ray_collection_filter *>(filter)->c_havok_ray_collection_filter::~c_havok_ray_collection_filter();
	static_cast<c_havok_collection_filter *>(filter)->c_havok_collection_filter::~c_havok_collection_filter();
	static_cast<c_a *>(filter)->c_a::~c_a();
}

void havok_mask_filter_destroy(c_havok_collision_filter_base *filter)
{
	havok_filter_destroy_bases(filter);
}

#include "havok_reference.h"

struct s_havok_body_observer_list;
extern s_havok_body_observer_list *g_havok_bsp_rigid_body;
/* the shape of the level's surfaces, which havok_bsp_create_structure_shapes makes if the level has a tree of
   them */
c_havok_reference_counted *g_havok_bsp_surface_shape;

/* Drops the references to the shape of the level's surfaces, if there is one, and to the level's body, and
   clears both. */
// @retail 0x1c2890
void havok_bsp_release_references(void)
{
	c_havok_reference_counted *shape = g_havok_bsp_surface_shape;
	if (shape)
	{
		havok_reference_remove(shape);
		g_havok_bsp_surface_shape = NULL;
	}
	havok_reference_remove((c_havok_reference_counted *)g_havok_bsp_rigid_body);
	g_havok_bsp_rigid_body = NULL;
}

#include "child_transform.h"

// @retail 0x1c24a0 deleting c_child_transform
