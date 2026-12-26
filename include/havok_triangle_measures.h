/* Capsule queries use the triangle's edge lengths and area to measure distances from its edges and face. */

#ifndef HAVOK_TRIANGLE_MEASURES_H
#define HAVOK_TRIANGLE_MEASURES_H

enum { k_havok_triangle_edge_count = 3 };

/* The capsule agent caches one reciprocal length per opposite corner, in corner order.
   The cross product length gives twice the area in squared distance units. */
struct s_havok_triangle_measures
{
	float inverse_edge_lengths[k_havok_triangle_edge_count];
	float inverse_double_area;
	float double_area;
};

#endif
