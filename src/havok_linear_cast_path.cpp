// @flags /O2 /GL-
// A linear cast stores its displacement, travel distance and tolerance together.
// Only the three spatial components contribute to the distance.
#include <xmmintrin.h>

class c_havok_linear_cast_path
{
public:
	char unknown0[8];
	long tolerance;
	char unknownc[4];
	__m128 vector;
	char unknown20[4];
	float length;

	void set(__m128 const *vector_, long value);
};

// @retail 0x30b710
void c_havok_linear_cast_path::set(__m128 const *vector_, long value)
{
	vector = *vector_;
	__m128 d = _mm_mul_ps(*vector_, *vector_);
	__m128 sum = _mm_add_ss(_mm_shuffle_ps(d, d, 0xaa), _mm_add_ss(_mm_shuffle_ps(d, d, 0x55), d));
	float result;
	_mm_store_ss(&result, _mm_sqrt_ss(sum));
	length = result;
	tolerance = value;
}
