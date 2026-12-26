/* Find how far two convex shapes penetrate. Each shape supplies support points in its own frame.
   The transform places the second shape in the first shape's frame for taking point differences. */

#ifndef HAVOK_SHAPE_PENETRATION_TEST_H
#define HAVOK_SHAPE_PENETRATION_TEST_H

#include <xmmintrin.h>

struct s_havok_penetration_transform;

#define k_simplex_max_vertex_count 4
enum { k_simplex_support_point_count = 2 * k_simplex_max_vertex_count };

/* The search pairs each point on the first shape with the point four entries later. */
struct s_havok_support_simplex
{
	union
	{
		struct
		{
			__m128 first[k_simplex_max_vertex_count];
			__m128 second[k_simplex_max_vertex_count];
		};
		__m128 points[k_simplex_support_point_count];
	};
	int count;
};

/* The first vertex and flat simplex cases set the weight to 0.5. The hull leaves it unchanged. */
struct s_havok_penetration_result
{
	__m128 direction;
	__m128 point;
	float distance;
	float weight;
};

/* The long arguments hold addresses. Update the simplex and its array of four point differences in place.
   Return 0 on success or 1 if the hull fills but still supplies a contact. Both write direction, point
   and distance to penetration. Return 2 if growth stalls or 20 hull attempts fail. A stalled search
   can leave penetration untouched. */
long __cdecl havok_shapes_compute_penetration(
	long first_shape, long second_shape, s_havok_penetration_transform const *transform,
	long initial_simplex, long point_differences, long penetration);

#endif
