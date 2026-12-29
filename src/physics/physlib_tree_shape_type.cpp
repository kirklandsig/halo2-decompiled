// @flags /O2 /GL-
// The type descriptor of tree shapes, and some methods of two kinds of them: c_physics_model_shape_tree in the
// tag of a physics model and c_physlib_level_tree_shape for the level. A type descriptor links the description of
// an object to the callbacks that read and write it (physlib_type_descriptor.h). Both kinds share the ray queries
// of c_physlib_tree_shape. Their sphere and box queries are in physlib_bsp_surface_shapes.cpp. The level's shape can
// also register a name.
// The caller sets the initial hit fraction in cast_ray's output.
// The child collection supplies the bounds used to measure reach along a direction.
#include "descriptor_callbacks.h"
#include "physlib_bsp_shape_owner.h"
#include "physlib_object_base.h"
#include <string.h>
#include "tag_shape_tree.h"
#include "shape_bounds_projection.h"
#include "physlib_shape_collection.h"
#include "physlib_shape_reference_descriptor.h"
#include "physlib_tree_shape_creation.h"

extern descriptor_callback const g_physlib_tree_shape_callback_table[k_physlib_descriptor_callback_count];

// The description adds the tree code after the inherited user value and child reference. 18 is the member's type
// and 2 its flags in s_physlib_type_member. No other entry has either value, so their meaning stays open. The
// member types are a list of their own, apart from the shape types of the collision dispatcher.
static s_physlib_type_member const tree_members[] = {
	{ "code", 0, 18, 0, 2, offsetof(s_physlib_tree_shape_description, tree_code) }
};

struct s_physlib_tree_shape_type
{
	c_physlib_type_descriptor fields;
};

// The type has no name. Its parent stands for the user value and the child reference. It declares no items
// and one member of its own.
s_physlib_tree_shape_type g_physlib_tree_shape_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_shape_reference_type, g_physlib_tree_shape_callback_table,
		(long)sizeof(s_physlib_tree_shape_description), 0, 0, (long)tree_members, 1)
};

// Returns the type descriptor shared by physics model and level tree shapes.
// @retail 0x2fdfe0
void *c_physics_model_shape_tree::get_type_descriptor()
{
    return &g_physlib_tree_shape_type;
}

// Gets the tree's bounds from its child collection.
// The shape in a tag has the layout of c_physlib_tree_shape, so the two ray queries below
// can run that class's methods on it.
void c_physics_model_shape_tree::get_bounds(s_physlib_bounds_transform const &transform, float tolerance, s_physlib_bounds &bounds) const
{
	((c_physlib_shape_ray_query const *)child)->bounds(&transform, tolerance,
		(s_physlib_shape_collection_bounds *)&bounds);
}

// Returns the largest dot product of direction with a corner of the tree's local bounds.
float c_physics_model_shape_tree::reach(__m128 const &direction) const
{
	return ((c_physlib_bounded_shape const *)this)->physlib_shape_reach_from_bounds(direction);
}

// Tells whether the ray hits a child and writes the last hit reported and its child key to output.
// The closest hit is guaranteed only if each child rejects hits beyond the current limit.
s_physlib_tree_cast_answer c_physics_model_shape_tree::cast_ray(void const *ray, void *output)
{
	return ((c_physlib_tree_shape *)this)->physlib_tree_shape_cast_ray(ray, output);
}

// Reports the ray's hits on the children to callback as the search finds them.
void c_physics_model_shape_tree::collect_hits(s_physlib_shape_ray const *ray, s_physlib_ray_body *body, c_query_callback *callback)
{
	((c_physlib_tree_shape *)this)->physlib_tree_shape_collect_hits(ray, body, callback);
}

// Copies up to size bytes of the shape's name into buffer and returns the full length of the name.
// A full buffer has no terminator.
// An unnamed shape returns zero and leaves the buffer untouched.
unsigned int c_physlib_level_tree_shape::copy_name(char *buffer, unsigned int size)
{
	return ((c_physlib_object_base *)this)->c_physlib_object_base::copy_name(buffer, size);
}

// Registers a name for the shape. A null name removes the shape from the name registry.
void c_physlib_level_tree_shape::set_name(char const *name)
{
	((c_physlib_object_base *)this)->c_physlib_object_base::set_name(name);
}

// The level's shape uses the same reach, cast_ray and collect_hits queries as c_physics_model_shape_tree.
float c_physlib_level_tree_shape::reach(__m128 const &direction) const
{
	return ((c_physlib_bounded_shape const *)this)->physlib_shape_reach_from_bounds(direction);
}

s_physlib_tree_cast_answer c_physlib_level_tree_shape::cast_ray(void const *ray, void *output)
{
	return physlib_tree_shape_cast_ray(ray, output);
}

void c_physlib_level_tree_shape::collect_hits(s_physlib_shape_ray const *ray, s_physlib_ray_body *body, c_query_callback *callback)
{
	physlib_tree_shape_collect_hits(ray, body, callback);
}
