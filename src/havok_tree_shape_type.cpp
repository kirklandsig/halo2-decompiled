// @flags /O2 /GL-
// Physics models and level geometry share the tree shape type and its ray queries.
// The caller sets the initial hit fraction in cast_ray's output.
// The child collection supplies the bounds used to measure reach along a direction.
#include "descriptor_callbacks.h"
#include "havok_bsp_shape_owner.h"
#include "havok_object_base.h"
#include <string.h>
#include "tag_shape_tree.h"
#include "shape_bounds_projection.h"
#include "havok_shape_collection.h"
#include "havok_shape_reference_descriptor.h"

extern descriptor_callback const g_havok_tree_shape_callback_table[6];

// The 12-byte description adds the tree code at offset 8 after the inherited user value and child reference.
static s_havok_type_member const tree_members[] = {
	{ "code", 0, 18, 0, 2, 8 }
};

struct s_havok_tree_shape_type
{
	c_havok_type_descriptor fields;
};

s_havok_tree_shape_type g_havok_tree_shape_type = {
	c_havok_type_descriptor(0, (long)&g_havok_shape_reference_type, g_havok_tree_shape_callback_table,
		12, 0, 0, (long)tree_members, 1)
};

// @retail 0x2fdfe0
void *c_physics_model_shape_tree::get_type_descriptor()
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
	return ((c_havok_tree_shape *)this)->havok_tree_shape_cast_ray(ray, output);
}

void c_physics_model_shape_tree::collect_hits(s_havok_shape_ray const *ray, s_havok_ray_body *body, c_query_callback *callback)
{
	((c_havok_tree_shape *)this)->havok_tree_shape_collect_hits(ray, body, callback);
}

// The name copy returns the full length. A full buffer has no terminator.
// An unnamed shape returns zero and leaves the buffer untouched.
unsigned int c_havok_level_tree_shape::copy_name(char *buffer, unsigned int size)
{
	return ((c_havok_object_base *)this)->c_havok_object_base::copy_name(buffer, size);
}

// A null name removes the shape from the name registry.
void c_havok_level_tree_shape::set_name(char const *name)
{
	((c_havok_object_base *)this)->c_havok_object_base::set_name(name);
}

float c_havok_level_tree_shape::reach(__m128 const &direction) const
{
	return ((c_havok_bounded_shape const *)this)->havok_shape_reach_from_bounds(direction);
}

s_havok_tree_cast_answer c_havok_level_tree_shape::cast_ray(void const *ray, void *output)
{
	return havok_tree_shape_cast_ray(ray, output);
}

void c_havok_level_tree_shape::collect_hits(s_havok_shape_ray const *ray, s_havok_ray_body *body, c_query_callback *callback)
{
	havok_tree_shape_collect_hits(ray, body, callback);
}
