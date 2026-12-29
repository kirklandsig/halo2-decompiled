// @flags /O2 /GL-
// A penetration search shifts the second shape by a repeatable offset before trying again.

#include "physlib_shape_penetration_test.h"
#include "physlib_query_transform.h"

#define k_penetration_retry_multiplier 1103515245
#define k_penetration_retry_increment 12345
#define k_penetration_retry_mask 0x7fffffff
#define k_penetration_retry_scale 4.656612873077393e-10f

// Generates a repeatable pseudorandom offset for the second shape.
// The first retry uses no offset. Each later retry uses its attempt number as the seed.
// Only x, y and z are written.
// Each step multiplies the seed by 1103515245, adds 12345 and keeps the low 31 bits.
// Multiplying by 1 / 2^31 converts the result to a fraction.
// low and high do not bound the result. Each component is (high - low) * (fraction + low).
// @retail 0x309270
void c_physlib_random_vector_generator::physlib_penetration_generate_retry_offset(long seed, float low, float high, float *out)
{
	float const range = high - low;
	for (int i = 0; i < k_physlib_query_axis_count; i++)
	{
		seed = (seed * k_penetration_retry_multiplier + k_penetration_retry_increment) & k_penetration_retry_mask;
		float const unit = seed * k_penetration_retry_scale;
		out[i] = range * (unit + low);
	}
}
