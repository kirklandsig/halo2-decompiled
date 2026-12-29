/* Two small views of the search that measures how deep two convex shapes penetrate each other. The whole
   search is c_physlib_convex_penetration_query in physlib_shape_penetration_test.h.
   A support point is the farthest point of a shape in some direction. c_physlib_pair_support_query finds one on
   each shape, in opposite directions. The first point minus the second is one vertex of a simplex, a point,
   edge, triangle or tetrahedron that the search grows around the origin. c_physlib_simplex_builder adds it. */

#ifndef PHYSLIB_SIMPLEX_SUPPORT_VERTEX_H
#define PHYSLIB_SIMPLEX_SUPPORT_VERTEX_H

#include <xmmintrin.h>
#include "layout_checks.h"

// The search takes lengths up to this one for zero, in world units.
#define k_penetration_tolerance 0.001f

// The search keeps the second support point in both local frames so it can subtract points
// in the first frame and still recover the original pair. s_physlib_shape_pair_support_view in
// physlib_shape_penetration_test.h is the same record with vectors that have constructors.
struct s_physlib_shape_pair_support
{
	__m128 first; // In the first shape's frame.
	__m128 second; // In the second shape's frame.
	__m128 second_placed; // The same point in the first shape's frame.
};

class c_physlib_support_shape;

class c_physlib_pair_support_query
{
public:
	// The placement of the second shape in the first shape's frame.
	__m128 axes[3];
	__m128 position;
	c_physlib_support_shape *first;
	c_physlib_support_shape *second;

	// Finds the farthest point of the first shape along direction and of the second shape against it.
	// direction is in the first shape's frame.
	void physlib_pair_get_support_points(__m128 const *direction, s_physlib_shape_pair_support *out) const;
};

struct s_physlib_support_simplex;

class c_physlib_simplex_builder
{
public:
	char placement_and_shapes[0x48]; // The fields of c_physlib_pair_support_query.
	s_physlib_support_simplex *simplex;
	long attempts;
	__m128 *differences; // One for each vertex: the first support point minus the placed second one.

	// Appends a vertex. The caller makes sure that the simplex has fewer than four.
	void add(s_physlib_shape_pair_support const *vertex);
};

CHECK_SIZE(s_physlib_shape_pair_support, 0x30);

#endif
