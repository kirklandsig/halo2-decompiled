// @flags /O2 /GL-
// Physics models and level geometry share the tree shape type and its ray queries.
// The child collection supplies the bounds used to measure reach along a direction.
#include "descriptor_callbacks.h"
#include "havok_bsp_shape_owner.h"
#include "havok_bsp_surface_keys.h"
#include <string.h>
#include "tag_shape_tree.h"
#include "shape_bounds_projection.h"
#include "havok_shape_collection.h"

extern descriptor_callback const g_havok_tree_shape_callback_table[6];
struct s_havok_shape_reference_type;
extern s_havok_shape_reference_type g_havok_shape_reference_type;

// The 12-byte description adds the tree code at offset 8 after the inherited user value and child reference.
static s_havok_type_member const tree_members[] = {
	{ "code", 0, 18, 0, 2, 8 }
};

struct s_havok_tree_shape_type
{
	c_havok_type_descriptor fields;
};

s_havok_tree_shape_type g_havok_tree_shape_type = {
	c_havok_type_descriptor(0, (long)&g_havok_shape_reference_type, g_havok_tree_shape_callback_table, 12, 0, 0, (long)tree_members, 1)
};

// @retail 0x2fdfe0
void *c_physics_model_shape_tree::v3()
{
    return &g_havok_tree_shape_type;
}

void c_physics_model_shape_tree::get_bounds(s_havok_bounds_transform const &transform, float tolerance, s_havok_local_bounds &bounds) const
{
	((c_havok_shape_ray_query const *)child)->bounds(&transform, tolerance, (s_havok_shape_collection_bounds *)&bounds);
}

float c_physics_model_shape_tree::reach(__m128 const &direction) const
{
	return ((c_havok_bounded_shape const *)this)->havok_shape_reach_from_bounds(direction);
}

s_havok_tree_cast_answer c_physics_model_shape_tree::cast_ray(void const *ray, void *output)
{
	return ((c_shape_library_base_a *)this)->havok_tree_shape_cast_ray(ray, output);
}

void c_physics_model_shape_tree::collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback)
{
	((c_shape_library_base_a *)this)->havok_tree_shape_collect_hits(ray, output, callback);
}

// The name copy returns the full length even if the buffer truncates it. An unnamed shape returns zero.
unsigned int c_shape_owner::v1(char *buffer, unsigned int size)
{
	return ((c_a *)this)->c_a::v1(buffer, size);
}

// A null name removes the shape from the name registry.
void c_shape_owner::v2(char const *name)
{
	((c_a *)this)->c_a::v2(name);
}

float c_shape_owner::reach(__m128 const &direction) const
{
	return ((c_havok_bounded_shape const *)this)->havok_shape_reach_from_bounds(direction);
}

s_havok_tree_cast_answer c_shape_owner::cast_ray(void const *ray, void *output)
{
	return havok_tree_shape_cast_ray(ray, output);
}

void c_shape_owner::collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback)
{
	havok_tree_shape_collect_hits(ray, output, callback);
}
