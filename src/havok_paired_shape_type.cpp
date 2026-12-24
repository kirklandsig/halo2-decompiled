// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "paired_shape.h"
#include "shape_bounds_projection.h"
#include "word_holder_2df1f0.h"

extern descriptor_callback const g_4133e0[6];
struct object_4802f8;
extern object_4802f8 g_4802f8;

struct object_48052c
{
	eight_values_2d96c0 fields;
};

object_48052c g_48052c = {
	eight_values_2d96c0(0, (long)&g_4802f8, g_4133e0, 0xc, 0, 0, 0, 0) // verified at 0x378fb0
};

// @retail 0x2fe0b0
void *c_pair_shape::v3()
{
    return &g_48052c;
}

void c_pair_shape::get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const
{
	((shape_ray_2fbb70 const *)first)->bounds(transform, tolerance, out);
}

void *c_shape_query_base::v3()
{
	return ((class_2df1f0 *)this)->function_2df1f0();
}

float c_shape_query_base::reach(__m128 const &direction) const
{
	return ((shape_2df220 const *)this)->function_2df220(direction);
}
