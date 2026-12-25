#ifndef HAVOK_TRIANGLE_MEASURES_H
#define HAVOK_TRIANGLE_MEASURES_H

// The scale factors of a triangle. Edge i lies opposite corner i. The double area is the length of the cross
// product of two edges.
struct s_havok_triangle_measures
{
	float inverse_edge_lengths[3];
	float inverse_double_area;
	float double_area;
};

#endif
