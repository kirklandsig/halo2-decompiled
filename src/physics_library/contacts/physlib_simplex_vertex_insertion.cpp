// @flags /O2 /GL-
// The search for the penetration of two shapes keeps up to four vertices in its simplex. For each vertex
// it stores one support point from each shape in that shape's own frame. A support point is the farthest
// point in a chosen direction.
// The differences of the pairs, in the first shape's frame, guide the next step of the search.
#include "physlib_simplex_support_vertex.h"
#include "physlib_shape_penetration_test.h"

// Appends a pair of support points and their difference to the simplex. There is no test for a full simplex,
// so the caller makes sure that it holds fewer than four pairs.
// The third vector is the second point transformed into the first shape's frame.
// @retail 0x309200
void c_physlib_simplex_builder::add(s_physlib_shape_pair_support const *vertex)
{
	differences[simplex->count] = _mm_sub_ps(vertex->first, vertex->second_placed);
	simplex->first[simplex->count] = vertex->first;
	simplex->second[simplex->count] = vertex->second;
	simplex->count++;
}
