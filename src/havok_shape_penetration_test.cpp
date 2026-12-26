// @flags /O2 /GL-
// The penetration search updates the caller's simplex and point differences in place.
// Each shape supplies points in its own frame. The differences are in the first shape's frame.

#include <xmmintrin.h>
#include "havok_timer_marks.h"
#include "havok_shape_penetration_test.h"

struct s_havok_penetration_transform
{
	__m128 rows[4];
};

class c_havok_convex_penetration_query
{
public:
	s_havok_penetration_transform transform;
	long first;
	long second;
	long simplex;
	long attempts;
	long differences;

	long havok_convex_query_penetration(long penetration);
};

// Status 0 means success, including an early return when the first support pair is at most
// 0.001 units apart. Status 1 means the hull filled up but still supplied a contact.
// Status 2 means simplex growth stalled or the hull failed 20 times. A stalled simplex
// can return without writing a direction, point or distance to penetration.
// @retail 0x30a6b0
long __cdecl havok_shapes_compute_penetration(
	long first_shape, long second_shape, s_havok_penetration_transform const *transform,
	long initial_simplex, long point_differences, long penetration)
{
	havok_timer_try_append("TtPenetration");
	c_havok_convex_penetration_query query;
	query.transform.rows[0] = transform->rows[0];
	query.transform.rows[1] = transform->rows[1];
	query.transform.rows[2] = transform->rows[2];
	query.transform.rows[3] = transform->rows[3];
	query.first = first_shape;
	query.second = second_shape;
	query.simplex = initial_simplex;
	query.attempts = 0;
	query.differences = point_differences;
	long const result = query.havok_convex_query_penetration(penetration);
	havok_timer_try_append("Et");
	return result;
}
