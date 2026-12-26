// @flags /O2 /GL-
// The local bounding box gives an upper bound on how far a shape reaches in a given direction.

#include <xmmintrin.h>

static __declspec(align(16)) const unsigned long reach_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

inline __m128 havok_shape_reach_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// Each column of the 3 by 4 transform occupies a four-component vector.
struct s_havok_bounds_transform
{
	__m128 columns[4];

	void load_unit_columns()
	{
		__m128 zero = _mm_setzero_ps();
		columns[0] = zero;
		columns[1] = zero;
		columns[2] = zero;
		float *elements = (float *)columns;
		elements[0] = 1.0f;
		elements[5] = 1.0f;
		elements[10] = 1.0f;
		columns[3] = zero;
	}
};

struct s_havok_local_bounds
{
	__m128 lower;
	__m128 upper;
};

class c_havok_bounded_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	// The tolerance expands the box around the transformed shape.
	virtual void slot_6(s_havok_bounds_transform const &transform, float tolerance, s_havok_local_bounds &out) const {}

	float havok_shape_reach_from_bounds(__m128 const &direction) const;
};

// The signs of the direction components select the farthest corner of the local box.
// The result is its dot product with the direction, which need not be a unit vector.
// @retail 0x2df220
float c_havok_bounded_shape::havok_shape_reach_from_bounds(__m128 const &direction) const
{
	s_havok_bounds_transform identity;
	identity.load_unit_columns();
	s_havok_local_bounds bounds;
	slot_6(identity, 0.0f, bounds);
	__m128 const d = direction;
	__m128 const lower = bounds.lower;
	__m128 const upper = bounds.upper;
	__m128 const center = _mm_mul_ps(havok_shape_reach_splat(0.5f), _mm_add_ps(upper, lower));
	__m128 const extent = _mm_mul_ps(havok_shape_reach_splat(0.5f), _mm_sub_ps(upper, lower));
	__m128 const corner = _mm_add_ps(_mm_xor_ps(extent, _mm_and_ps(d, *(__m128 const *)reach_sign_mask)), center);
	__m128 const product = _mm_mul_ps(corner, d);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}
