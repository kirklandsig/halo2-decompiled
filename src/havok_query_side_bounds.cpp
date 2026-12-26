// @flags /O2 /GL-
// Pair queries use the bounds of shape A in shape B's frame, expanded by the query tolerance.
// A cast also includes the space swept along the path.

#include "havok_relative_bounds.h"

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
	void inverse_product(const c_query_transform *a, const c_query_transform *b);
};

struct s_havok_turned_direction
{
	__m128 value;
	void rotate(const c_query_transform *matrix, const __m128 *direction);
	void inverse_rotate(const c_query_transform *matrix, const __m128 *direction);
};

struct s_havok_bounds_side_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

class c_havok_bounds_shape_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void bounds(c_query_transform const *transform, float tolerance, s_havok_relative_bounds *out) const {}
};

// The key identifies the part of the parent shape involved in the query.
struct s_havok_bounds_query_side
{
	c_havok_bounds_shape_view const *shape;
	long key;
	s_havok_bounds_side_placement const *placement;
	s_havok_bounds_query_side const *parent;
};

struct s_havok_bounds_query_input
{
	void *dispatcher;
	void *filter;
	float tolerance;
	long field_c;
	__m128 path;
};

// Rotate the path into B's frame. On each axis, extend only the end of the box that faces
// the direction of travel.
// @retail 0x2e9140
void __cdecl havok_compute_swept_bounds(void const *first_body, void const *reference_body, void const *input, s_havok_relative_bounds *bounds)
{
	s_havok_bounds_query_side const *side_a = (s_havok_bounds_query_side const *)first_body;
	s_havok_bounds_query_side const *side_b = (s_havok_bounds_query_side const *)reference_body;
	s_havok_bounds_query_input const *query = (s_havok_bounds_query_input const *)input;
	c_query_transform a_in_b;
	a_in_b.inverse_product(&side_b->placement->transform, &side_a->placement->transform);
	side_a->shape->bounds(&a_in_b, query->tolerance, bounds);
	s_havok_turned_direction path;
	path.inverse_rotate(&side_b->placement->transform, &query->path);
	__m128 zero = _mm_setzero_ps();
	_mm_store_ps((float *)&bounds->minimum, _mm_add_ps(bounds->minimum, _mm_min_ps(zero, path.value)));
	bounds->maximum = _mm_add_ps(bounds->maximum, _mm_max_ps(zero, path.value));
}

// @retail 0x2e91c0
void __cdecl havok_compute_relative_bounds(void const *first_body, void const *reference_body, void const *input, s_havok_relative_bounds *bounds)
{
	s_havok_bounds_query_side const *side_a = (s_havok_bounds_query_side const *)first_body;
	s_havok_bounds_query_side const *side_b = (s_havok_bounds_query_side const *)reference_body;
	c_query_transform a_in_b;
	a_in_b.inverse_product(&side_b->placement->transform, &side_a->placement->transform);
	side_a->shape->bounds(&a_in_b, ((s_havok_bounds_query_input const *)input)->tolerance, bounds);
}
