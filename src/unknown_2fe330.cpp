// @flags /O2 /GL-
// Havok (third-party physics library): an accessor that returns a small
// descriptor by value (hidden return pointer).

#include "box_shape.h"

typedef descriptor_2fcb50 descriptor_2fe330;

// @retail 0x2fe330
descriptor_2fcb50 c_box_shape::get_descriptor() const
{
	return descriptor_2fe330(8, 0x10, true);
}

struct answer_2fe550
{
	char value;

	answer_2fe550(bool value_) : value((char)value_) {}
};

struct segment_2fe550;
struct hit_2fe550;

class box_2fe550
{
public:
	char unknown0[0x10];
	__m128 half_extents;

	answer_2fe550 function_2fe550(segment_2fe550 const *segment, hit_2fe550 *hit) const;
};

hit_2fcc80 c_box_shape::cast_ray(ray_input_2fcc80 const *input, ray_output_2fcc80 *output) const
{
	answer_2fe550 result = ((box_2fe550 const *)this)->function_2fe550(
		(segment_2fe550 const *)input, (hit_2fe550 *)output);
	hit_2fcc80 hit = { result.value != 0 };
	return hit;
}
