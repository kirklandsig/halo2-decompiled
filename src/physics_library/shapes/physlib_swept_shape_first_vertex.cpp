// @flags /O2 /GL-
// The search for the closest points of two convex shapes asks a shape for its first vertex to choose
// the first direction (physlib_convex_search_initialization.cpp).
// The swept shape takes this vertex directly from the child without adding the sweep offset.

#include "physlib_swept_shape.h"

// The child as this query sees it. The slots before get_first_vertex hold the places of the child's other virtual
// functions.
struct c_physlib_first_vertex_shape
{
	virtual void destructor_slot() = 0;
	virtual void copy_name_slot() = 0;
	virtual void set_name_slot() = 0;
	virtual void get_type_descriptor_slot() = 0;
	virtual void add_referenced_object_slot() = 0;
	virtual void shape_kind_slot() = 0;
	virtual void get_bounds_slot() = 0;
	virtual void reach_slot() = 0;
	virtual void cast_ray_slot() = 0;
	virtual void collect_hit_slot() = 0;
	virtual void get_descriptor_slot() = 0;
	virtual void get_vertices_slot() = 0;
	virtual void get_support_slot() = 0;
	virtual void gather_vertices_slot() = 0;
	virtual void get_first_vertex(__m128 *out) const = 0;
};

// Writes the first child vertex to out in the child's local coordinates.
// @retail 0x2dbd30
void c_physlib_swept_shape::get_first_vertex(__m128 *out) const
{
	((c_physlib_first_vertex_shape const *)child)->get_first_vertex(out);
}
