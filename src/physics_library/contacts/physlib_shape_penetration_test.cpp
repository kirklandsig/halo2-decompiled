// @flags /O2 /GL-
// Measures how far two convex shapes penetrate each other. This entry point fills in a query and runs it.
// The search is in physlib_convex_penetration_query.cpp. It grows a simplex and then expands a convex hull from it.
// The penetration search updates the caller's simplex and point differences in place.
// The simplex holds up to four pairs of points, one point from each shape in its own frame.
// Each difference subtracts the second point from the first after placing both in the first shape's frame.

#include <xmmintrin.h>
#include "physlib_timer_marks.h"
#include "physlib_shape_penetration_test.h"

// The long arguments hold addresses. penetration points to an s_physlib_penetration_result
// for the direction, contact point and signed distance. A negative distance normally indicates overlap.
// A full hull or exhausted retries can give -FLT_MAX from a discarded face.
// Status 0 means success. Status 1 means the hull filled up but still supplied a contact.
// Status 2 means the simplex stalls or the hull exhausts its retries.
// A stalled simplex can leave the output untouched. Exhausted retries still give a contact from the last face.
// @retail 0x30a6b0
long __cdecl physlib_shapes_compute_penetration(
	long first_shape, long second_shape, s_physlib_penetration_transform const *transform,
	long initial_simplex, long point_differences, long penetration)
{
	physlib_timer_try_append("TtPenetration");
	c_physlib_convex_penetration_query query;
	query.transform.columns[0] = transform->columns[0];
	query.transform.columns[1] = transform->columns[1];
	query.transform.columns[2] = transform->columns[2];
	query.transform.columns[3] = transform->columns[3];
	query.first = (c_physlib_support_shape *)first_shape;
	query.second = (c_physlib_support_shape *)second_shape;
	query.simplex = (s_physlib_support_simplex *)initial_simplex;
	query.attempts = 0;
	query.differences = (__m128 *)point_differences;
	long const result = query.physlib_convex_query_penetration(penetration);
	physlib_timer_try_append("Et");
	return result;
}
