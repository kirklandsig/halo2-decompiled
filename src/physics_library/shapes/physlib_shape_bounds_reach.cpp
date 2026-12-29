// @flags /O2 /GL-
// The local bounding box gives an upper bound on how far a shape reaches in a given direction.

#include "physlib_matrix_compare.h"
#include "shape_bounds_projection.h"
#include "physlib_query_transform.h"
#include "physlib_collection_queries.h"

static __declspec(align(16)) const unsigned long reach_sign_mask[k_physlib_matrix_lane_count] =
{
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask
};

// Repeats the scalar in all four lanes.
inline __m128 physlib_shape_reach_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Each column of the 3 by 4 transform occupies a four-component vector.
struct s_physlib_bounds_transform
{
	__m128 columns[4];

	void load_unit_columns()
	{
		__m128 zero = _mm_setzero_ps();
		columns[0] = zero;
		columns[1] = zero;
		columns[2] = zero;
		columns[0].m128_f32[0] = 1.0f;
		columns[1].m128_f32[1] = 1.0f;
		columns[2].m128_f32[2] = 1.0f;
		columns[3] = zero;
	}
};

// Gives an upper bound on the shape's reach along a direction, which need not be a unit vector.
// The signs of the direction components select the farthest corner of the local box.
// The result is that corner's dot product with the direction.
// @retail 0x2df220
float c_physlib_bounded_shape::physlib_shape_reach_from_bounds(__m128 const &direction) const
{
	s_physlib_bounds_transform identity;
	identity.load_unit_columns();
	s_physlib_bounds bounds;
	get_bounds(identity, 0.0f, bounds);
	__m128 const d = direction;
	__m128 const lower = bounds.lower;
	__m128 const upper = bounds.upper;
	__m128 const center = _mm_mul_ps(physlib_shape_reach_splat(0.5f), _mm_add_ps(upper, lower));
	__m128 const extent = _mm_mul_ps(physlib_shape_reach_splat(0.5f), _mm_sub_ps(upper, lower));
	// The mask selects just the sign bit of each direction component to flip the corresponding extent.
	__m128 const corner = _mm_add_ps(_mm_xor_ps(extent, _mm_and_ps(d, *(__m128 const *)reach_sign_mask)), center);
	__m128 const product = _mm_mul_ps(corner, d); // The shuffles below add the products of y (0x55) and z (0xaa) to x.
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
	return result;
}
