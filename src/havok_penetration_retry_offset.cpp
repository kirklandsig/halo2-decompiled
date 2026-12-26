// @flags /O2 /GL-
// A penetration search shifts the second shape by a repeatable offset before trying again.

class c_havok_random_vector_generator
{
public:
	void havok_penetration_generate_retry_offset(long seed, float low, float high, float *out);
};

// Only x, y and z are written, using successive values in a linear congruential sequence.
// After the first retry, the caller seeds each retry with its attempt number. The lower offset
// is added before scaling, so the output starts at (high - low) * low.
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
