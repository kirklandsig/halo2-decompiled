// @flags /O2 /GL-
// A linear cast stores its displacement, travel distance and tolerance together.
// Only the three spatial components contribute to the distance. The pair cast adds that
// distance to its search tolerance. The caller passes the requested float tolerance by its bits.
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

	void set(__m128 const *displacement, long tolerance_bits);
};

// @retail 0x30b710
void c_havok_linear_cast_path::set(__m128 const *displacement, long tolerance_bits)
{
	vector = *displacement;
	__m128 squares = _mm_mul_ps(*displacement, *displacement);
	__m128 length_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
	float distance;
	_mm_store_ss(&distance, _mm_sqrt_ss(length_squared));
	length = distance;
	tolerance = tolerance_bits;
}
