// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object kept for a pair
// of shapes one of which is a triangle, holding the terms that solve for a
// point's weights in the triangle's plane and four unset indices, either way
// round.
#include <xmmintrin.h>
#include "pair_agent_2ed170.h"

#include "triangle_terms_2f7b20.h"

// a triangle against another shape: the terms that solve for a point's
// weights in the triangle's plane, and eight indices that start unset
// @retail 0x2f7b20
triangle_terms_2f7b20 *__cdecl function_2f7b20(description_2ed170 const *description, triangle_2f7b20 const **other, dispatcher_2ed170 **dispatcher, long arg_3)
{
	return new triangle_terms_2f7b20(other, arg_3);
}

// the same with the two shapes the other way round
// @retail 0x2f7bb0
swapped_triangle_terms_2f7b20 *__cdecl function_2f7bb0(triangle_2f7b20 const **description, typed_2ed170 **other, dispatcher_2ed170 **dispatcher, long arg_3)
{
	return new swapped_triangle_terms_2f7b20(description, arg_3);
}
