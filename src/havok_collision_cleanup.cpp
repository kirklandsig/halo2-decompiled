// @flags /O2 /Ob1 /Gr /GL-
#include "base_definitions.h"
#include "globals.h"
#include "havok_bsp_surface_keys.h"

// Returns the fixed-size block for a transformed child shape to the allocator.
// @retail 0x1c2480
void __cdecl havok_child_transform_free(void *arg_0)
{
	g_havok_memory_allocator->allocate((long)arg_0, 0x50, 0x22);
}

struct s_havok_allocation_header
{
	long field_0;
	word allocation_size;
};

// Frees a three-axis sweep object using the size recorded in its header.
// @retail 0x1c24d0
void __cdecl havok_axis_sweep_free(void *arg_0)
{
	g_havok_memory_allocator->allocate((long)arg_0, ((s_havok_allocation_header *)arg_0)->allocation_size, 0x1c);
}

// Returns a collision shape block to the allocator using its stored size.
// @retail 0x1c2560
void __cdecl havok_shape_block_free(void *arg_0)
{
	g_havok_memory_allocator->allocate((long)arg_0, ((s_havok_allocation_header *)arg_0)->allocation_size, 0x22);
}

class c_havok_collection_filter
{
public:
	virtual void function_1c2520() = 0;
	virtual ~c_havok_collection_filter() {}
};

// The marked interface destructors are emitted from havok_filter_destructors.cpp.

class c_havok_ray_collection_filter
{
public:
	virtual void function_1c2540() = 0;
	virtual ~c_havok_ray_collection_filter() {}
};

struct s_havok_filter_base : c_a
{
	long field_8;
};

class c_havok_collision_filter_base : public s_havok_filter_base, public c_havok_collection_filter, public c_havok_ray_collection_filter
{
public:
	virtual void function_1c2520() = 0;
	virtual void function_1c2540() = 0;
};

// Keep the existing external helpers for their public callers. Their
// complete-destructor retail identities are marked in havok_filter_destructors.cpp.
void havok_filter_destroy_bases(c_havok_collision_filter_base *arg_0)
{
	static_cast<c_havok_ray_collection_filter *>(arg_0)->c_havok_ray_collection_filter::~c_havok_ray_collection_filter();
	static_cast<c_havok_collection_filter *>(arg_0)->c_havok_collection_filter::~c_havok_collection_filter();
	static_cast<c_a *>(arg_0)->c_a::~c_a();
}

void havok_mask_filter_destroy(c_havok_collision_filter_base *arg_0)
{
	havok_filter_destroy_bases(arg_0);
}

#include "havok_reference.h"

struct s_havok_body_observer_list;
extern s_havok_body_observer_list *g_havok_bsp_rigid_body;
/* the bsp shape havok_bsp_create_structure_shapes makes */
c_havok_reference_counted *g_havok_bsp_surface_shape;

/* drops the references to the bsp shape havok_bsp_create_structure_shapes makes and to g_havok_bsp_rigid_body
   and clears both; retail builds it without link-time code generation (with
   it, the second release folds its count address into the object) */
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
