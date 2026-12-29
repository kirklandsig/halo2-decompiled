// @flags /O2 /GL-
// Finds the closest points on two finite segments. Each direction is the whole way from a segment's start to its
// end, so fraction 0 of it gives the start and fraction 1 the end.
#include "physlib_matrix_compare.h"
#include <math.h>
#include <xmmintrin.h>
#include "physlib_segment_closest_points.h"
#include "float_rounding.h"

// Finds the closest points on the two segments. Writes the first point, the offset from the second to the first
// and the squared distance between them. Returns the flags of the endpoints on which a point was clamped, such as
// k_first_segment_end_flag, or zero if neither was.
// An unrounded_real (float_rounding.h) keeps extra precision until the code stores it as a float.
// @retail 0x308590
int __cdecl physlib_segments_find_closest_points(
	__m128 const *first_start, __m128 const *first_direction,
	__m128 const *second_start, __m128 const *second_direction,
	s_physlib_segment_closest_points *result)
{
	unrounded_real second_fraction = 0.0f;
	__m128 const between = _mm_sub_ps(*second_start, *first_start);
	// Each dot product multiplies two vectors and adds the products of x, y and z. The shuffles bring y (0x55)
	// and z (0xaa) into the first lane, where the sum is made.
	__m128 product = _mm_mul_ps(*first_direction, *second_direction);
	float direction_dot;
	_mm_store_ss(&direction_dot, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
	product = _mm_mul_ps(*first_direction, between);
	float first_along;
	_mm_store_ss(&first_along, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
	product = _mm_mul_ps(*second_direction, between);
	float second_along;
	_mm_store_ss(&second_along, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
	product = _mm_mul_ps(*first_direction, *first_direction);
	float first_length_squared;
	_mm_store_ss(&first_length_squared, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
	product = _mm_mul_ps(*second_direction, *second_direction);
	float second_length_squared;
	_mm_store_ss(&second_length_squared, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));

	float const lengths = second_length_squared * first_length_squared;
	float const directions_squared = direction_dot * direction_dot;
	float const determinant = (float)fabs(lengths - directions_squared);
	unrounded_real numerator = (unrounded_real)second_length_squared * first_along - (unrounded_real)second_along * direction_dot;
	int flags;
	unrounded_real first_fraction;
	// The numerator divided by the determinant gives the fraction of the first direction at which the two infinite
	// lines are closest. It is clamped to the segment. The point there is projected onto the second segment below.
	// A zero determinant selects the first segment's end. For nearly parallel directions,
	// the same endpoint replaces an interior fraction to avoid dividing by a tiny determinant.
	if (numerator * determinant >= (unrounded_real)determinant * determinant)
	{
		first_fraction = 1.0f;
		flags = k_first_segment_end_flag;
	}
	else if ((float)numerator <= 0.0f)
	{
		first_fraction = 0.0f;
		flags = k_first_segment_start_flag;
	}
	else if (((unrounded_real)directions_squared + lengths) * k_parallel_determinant_ratio < determinant)
	{
		first_fraction = (float)numerator / (unrounded_real)determinant;
		flags = 0;
	}
	else
	{
		first_fraction = 1.0f;
		flags = k_first_segment_end_flag;
	}

	// Project the chosen first point onto the second segment. Until it is clamped or divided below,
	// second_fraction holds the fraction times the squared length of the second segment. Clamping here discards
	// the first endpoint flags because the projection back can change the first point.
	second_fraction = direction_dot * first_fraction - second_along;
	if (second_fraction >= second_length_squared)
	{
		second_fraction = 1.0f;
		flags = k_second_segment_end_flag;
	}
	else if ((float)second_fraction <= 0.0f)
	{
		second_fraction = 0.0f;
		flags = k_second_segment_start_flag;
	}
	else
	{
		second_fraction = (float)second_fraction / (unrounded_real)second_length_squared;
		goto placed;
	}
	{
		// After clamping the second point, project that endpoint back onto the first segment.
		numerator = (unrounded_real)direction_dot * second_fraction + first_along;
		if (numerator <= 0.0f)
		{
			first_fraction = 0.0f;
			flags |= k_first_segment_start_flag;
		}
		else if ((float)numerator >= first_length_squared)
		{
			first_fraction = 1.0f;
			flags |= k_first_segment_end_flag;
		}
		else
		{
			first_fraction = (float)numerator / (unrounded_real)first_length_squared;
		}
	}

placed:
	// Each splat repeats the fraction across the vector to place the point on its segment.
	__m128 const first_scale = _mm_set_ss((float)first_fraction);
	__m128 const first_point = _mm_add_ps(*first_start, _mm_mul_ps(_mm_shuffle_ps(first_scale, first_scale, k_physlib_splat_x), *first_direction));
	result->first_point = first_point;
	__m128 const second_scale = _mm_set_ss((float)second_fraction);
	__m128 &offset_field = result->offset;
	offset_field = _mm_sub_ps(first_point, _mm_add_ps(*second_start,
		_mm_mul_ps(_mm_shuffle_ps(second_scale, second_scale, k_physlib_splat_x), *second_direction)));
	__m128 const squares = _mm_mul_ps(result->offset, result->offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares)));
	result->distance_squared = distance_squared;
	return flags;
}
