// @flags /O2 /GL-
// A penetration search shifts the second shape by a repeatable offset before trying again.

#include "havok_shape_penetration_test.h"

// Generates a repeatable offset for the second shape when the penetration search retries.
// After the first retry, the caller seeds each retry with its attempt number. Only x, y and z are written.
// Each step multiplies the seed by 1103515245, adds 12345 and keeps the low 31 bits.
// Multiplying by 1 / 2^31 converts the result to a fraction.
// The lower offset is added before scaling, so each component starts at (high - low) * low.
// @retail 0x309270
void c_havok_random_vector_generator::havok_penetration_generate_retry_offset(long seed, float low, float high, float *out)
{
	float const range = high - low;
	for (int i = 0; i < 3; i++)
	{
		seed = (seed * 1103515245 + 12345) & 0x7fffffff;
		float const unit = seed * 4.656612873077393e-10f;
		out[i] = range * (unit + low);
	}
}
