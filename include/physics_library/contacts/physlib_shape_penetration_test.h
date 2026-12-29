/* Find how far two convex shapes penetrate. Each support point is the farthest point on a
   shape in a chosen direction, expressed in that shape's frame.
   The transform places the second shape in the first shape's frame for taking point differences. */

#ifndef PHYSLIB_SHAPE_PENETRATION_TEST_H
#define PHYSLIB_SHAPE_PENETRATION_TEST_H

#include <xmmintrin.h>
#include "physlib_simplex_support_vertex.h"

#include "layout_checks.h"

class c_physlib_support_shape;

struct s_physlib_penetration_transform
{
	__m128 columns[4];
};

#define k_simplex_max_vertex_count 4
enum { k_simplex_support_point_count = 2 * k_simplex_max_vertex_count };

/* The simplex is a point, segment, triangle or tetrahedron built from up to four pairs
   of support points. Each vertex is the first point minus the second in the first shape's frame.
   In the points array, the point on the second shape lies four entries after its partner. */
struct s_physlib_support_simplex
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

/* The search returns the penetration direction, the contact point in the first shape's frame
   and a signed distance. A negative distance normally gives the depth of overlap with its sign reversed.
   A full hull or exhausted retries can give -FLT_MAX from a discarded face.
   A first-vertex contact has a distance from 0 to 0.001. A flat simplex gives zero.
   The first vertex and flat simplex cases set the weight to 0.5. The hull leaves it unchanged.
   The caller in physlib_convex_feature_search.cpp does not read the weight. */
struct s_physlib_penetration_result
{
	__m128 direction;
	__m128 point;
	float distance;
	float weight;
};

/* Finds the penetration direction, contact point and distance between two convex shapes.
   The long arguments hold addresses. The search updates the simplex and its array of four
   point differences in place, then expands a convex hull from the tetrahedron if it can.
   Returns 0 on success or 1 if the hull fills but still supplies a contact. Both write
   the result to penetration. Collinear points or a nearly flat simplex can give zero depth.
   A stall without a contact returns 2 and can leave penetration untouched. After 20 failed
   hull attempts the search also returns 2, but still writes a contact from the last face. */
long __cdecl physlib_shapes_compute_penetration(
	long first_shape, long second_shape, s_physlib_penetration_transform const *transform,
	long initial_simplex, long point_differences, long penetration);

struct s_physlib_simplex_vector
{
	__m128 value;

	s_physlib_simplex_vector() {}
	s_physlib_simplex_vector(__m128 initial) : value(initial) {}
	s_physlib_simplex_vector(s_physlib_simplex_vector const &other) : value(other.value) {}
	s_physlib_simplex_vector &operator=(s_physlib_simplex_vector const &other)
	{
		value = other.value;
		return *this;
	}
	operator __m128() const { return value; }
};

// This view of s_physlib_shape_pair_support uses vector constructors and assignment to match the original's code.
struct s_physlib_shape_pair_support_view
{
	s_physlib_simplex_vector first;
	s_physlib_simplex_vector second;
	s_physlib_simplex_vector second_placed;
};

// The search tests both directions and keeps the larger projection of first - second_placed - origin.
// The distance scales with the length of the direction.
struct s_physlib_projected_support_point
{
	s_physlib_shape_pair_support_view support;
	float distance;
};

CHECK_SIZE(s_physlib_shape_pair_support_view, sizeof(s_physlib_shape_pair_support));
CHECK_OFFSET(s_physlib_projected_support_point, distance, 0x30);

// A one-byte result shared by physlib_simplex_add_first_vertex and the hull's has_vertex_room.
// The caller supplies storage through a hidden pointer.
// physlib_simplex_add_first_vertex returns true when the first point difference is within
// the penetration tolerance and the function writes the contact. A false result means
// the search needs more vertices.
class c_physlib_simplex_test_result
{
public:
	c_physlib_simplex_test_result() {}
	c_physlib_simplex_test_result(bool value_) : value((char)value_) {}

	char value;
};

// Adds the first three vertices to the simplex. This is a view of c_physlib_convex_penetration_query below,
// which casts itself to this class.
class c_physlib_simplex_support_search
{
public:
	__m128 axes[3];
	__m128 position;
	c_physlib_support_shape *first;
	c_physlib_support_shape *second;
	s_physlib_support_simplex *simplex;
	long attempts;
	__m128 *differences;

	void physlib_simplex_choose_farther_support(__m128 const *direction, __m128 const *origin, s_physlib_projected_support_point *out);
	c_physlib_simplex_test_result physlib_simplex_add_first_vertex(s_physlib_penetration_result *out);
	void physlib_simplex_add_second_vertex();
	void physlib_simplex_add_third_vertex();
};

// Generates a repeatable offset to shift the second shape when hull expansion fails.
// After the first retry, the attempt number seeds the three components.
// low and high do not bound the result. Each component is (high - low) times the sum of low
// and a pseudorandom fraction from 0 to 1.
class c_physlib_random_vector_generator
{
public:
	void physlib_penetration_generate_retry_offset(long seed, float low, float high, float *out);
};

/* The state of one penetration search. physlib_convex_query_penetration runs the search.
   The first three vectors rotate the second shape into the first shape's frame.
   Retries shift the fourth vector, the position of the second shape. */
class c_physlib_convex_penetration_query
{
public:
	union
	{
		s_physlib_penetration_transform transform;
		struct
		{
			__m128 axes[3];
			__m128 position;
		};
	};
	c_physlib_support_shape *first;
	c_physlib_support_shape *second;
	s_physlib_support_simplex *simplex;
	long attempts;
	__m128 *differences;

	long physlib_convex_query_penetration(long result_address);
};

CHECK_OFFSET(c_physlib_simplex_support_search, attempts, 0x4c);
CHECK_SIZE(c_physlib_convex_penetration_query, 0x60);
CHECK_OFFSET(c_physlib_convex_penetration_query, position, 0x30);
CHECK_OFFSET(c_physlib_convex_penetration_query, first, 0x40);
CHECK_OFFSET(c_physlib_convex_penetration_query, simplex, 0x48);
CHECK_OFFSET(c_physlib_convex_penetration_query, attempts, 0x4c);
CHECK_OFFSET(c_physlib_convex_penetration_query, differences, 0x50);

#endif
