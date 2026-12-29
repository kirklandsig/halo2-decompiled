// @flags /O2 /GL-
// Pair queries use the bounds of shape A in shape B's frame, expanded by the query tolerance.
// A cast also includes the space swept along the path.

#include "physlib_relative_bounds.h"
#include "physlib_query_transform.h"

// The queries here call only bounds. The six placeholders before it stand for the methods that come first in every
// shape. The last of them, slot 5, gives the shape's kind. They keep bounds in the seventh entry of the virtual table.
class c_physlib_bounds_shape_view
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void shape_kind_slot() {}
	virtual void bounds(c_query_transform const *transform, float tolerance, s_physlib_relative_bounds *out) const {}
};

// The key identifies the part of the parent shape involved in the query.
struct s_physlib_bounds_query_side
{
	c_physlib_bounds_shape_view const *shape;
	long key;
	s_physlib_query_placement const *placement;
	s_physlib_bounds_query_side const *parent;
};

struct s_physlib_bounds_query_input
{
	void *dispatcher;
	void *filter;
	float tolerance;
	long config; // The settings of a cast, as in s_physlib_swapped_cast_header. The bounds do not need them.
	__m128 path; // Only a cast has one: A's whole displacement in world space.
};

// Gives the box in B's frame that contains A throughout the cast, expanded by the query tolerance.
// The path is rotated into B's frame. On each axis, only the end of the box that faces the direction
// of travel moves outward.
// @retail 0x2e9140
void __cdecl physlib_compute_swept_bounds(void const *first_body, void const *reference_body, void const *input, s_physlib_relative_bounds *bounds)
{
	s_physlib_bounds_query_side const *side_a = (s_physlib_bounds_query_side const *)first_body;
	s_physlib_bounds_query_side const *side_b = (s_physlib_bounds_query_side const *)reference_body;
	s_physlib_bounds_query_input const *query = (s_physlib_bounds_query_input const *)input;
	c_query_transform a_in_b;
	a_in_b.inverse_product(&side_b->placement->transform, &side_a->placement->transform);
	side_a->shape->bounds(&a_in_b, query->tolerance, bounds);
	s_physlib_turned_direction path;
	path.inverse_rotate(&side_b->placement->transform, &query->path);
	__m128 zero = _mm_setzero_ps();
	// The aligned store takes the address of the first float in the minimum corner.
	_mm_store_ps((float *)&bounds->minimum, _mm_add_ps(bounds->minimum, _mm_min_ps(zero, path.value)));
	bounds->maximum = _mm_add_ps(bounds->maximum, _mm_max_ps(zero, path.value));
}

// Gives the box in B's frame that contains A at its current placement, expanded by the query tolerance.
// @retail 0x2e91c0
void __cdecl physlib_compute_relative_bounds(void const *first_body, void const *reference_body, void const *input, s_physlib_relative_bounds *bounds)
{
	s_physlib_bounds_query_side const *side_a = (s_physlib_bounds_query_side const *)first_body;
	s_physlib_bounds_query_side const *side_b = (s_physlib_bounds_query_side const *)reference_body;
	c_query_transform a_in_b;
	a_in_b.inverse_product(&side_b->placement->transform, &side_a->placement->transform);
	side_a->shape->bounds(&a_in_b, ((s_physlib_bounds_query_input const *)input)->tolerance, bounds);
}
