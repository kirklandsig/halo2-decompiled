// @flags /O2 /GL-
// A linear cast stores its displacement, travel distance and tolerance together.
// Only the three spatial components contribute to the distance. The pair cast adds that
// distance to its search tolerance. The caller passes the requested float tolerance by its bits.
#include "physlib_linear_cast_path.h"
#include "physlib_matrix_compare.h"

// @retail 0x30b710
void c_physlib_linear_cast_path::set(__m128 const *displacement, long tolerance_bits)
{
	this->displacement = *displacement;
	__m128 squares = _mm_mul_ps(*displacement, *displacement);
	__m128 length_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares));
	float distance;
	_mm_store_ss(&distance, _mm_sqrt_ss(length_squared));
	extra_tolerance = distance;
	tolerance = tolerance_bits;
}
