// @flags /O2 /GL-
// Havok (third-party physics library): three pseudo-random values from a
// linear congruential sequence, mapped by a lower value and a range.

class c_havok_random_vector_generator
{
public:
	void havok_penetration_generate_retry_offset(long seed, float low, float high, float *out);
};

// Generates three repeatable offsets from a seed to shift the second shape before retrying the search.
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
