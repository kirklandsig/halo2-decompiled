// @flags /O2 /GL-
// Havok (third-party physics library): clearing a pair of vectors.
#include "shape_contact_listener.h"
#include "shape_bounds_projection.h"
#include "pair_query_2f4380.h"

// @retail 0x2fdfb0
void c_shape_contact_listener::get_bounds(transform_2df220 const &transform, float tolerance, __m128 *out) const
{
	out[0] = _mm_setzero_ps();
	out[1] = _mm_setzero_ps();
}

float c_shape_contact_listener::reach(__m128 const &direction) const
{
	return ((shape_2df220 const *)this)->function_2df220(direction);
}

void c_shape_contact_listener::collect_hits(void const *ray, void const *body, void const *collector)
{
	((class_2fec10 *)this)->function_2dae30(ray, body, collector);
}
