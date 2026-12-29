/* Capsule queries use the triangle's edge lengths and area to measure distances from its edges and face. */

#ifndef PHYSLIB_TRIANGLE_MEASURES_H
#define PHYSLIB_TRIANGLE_MEASURES_H

enum { k_physlib_triangle_edge_count = 3 };

/* The capsule-triangle collision agent (the handler for a capsule and a triangle) caches the
   reciprocal length of the edge opposite each corner, in corner order. The triangle must have
   nonzero area. The cross product length gives twice the area in squared distance units. */
struct s_physlib_triangle_measures
{
	float inverse_edge_lengths[k_physlib_triangle_edge_count];
	float inverse_double_area;
	float double_area;
};

#endif
