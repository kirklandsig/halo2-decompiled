// @flags /O2 /GL-
// A convex shape's reach along a unit direction is the projection of its support vertex plus its radius.

#include <xmmintrin.h>

enum
{
	k_shuffle_splat_y = 0x55,
	k_shuffle_splat_z = 0xaa
};

class c_havok_convex_reach_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void support(__m128 const *direction, __m128 *out) const {}

	char unknown4[8];
	float radius;

	float reach(__m128 const *direction) const;
};

// @retail 0x2df0b0
float c_havok_convex_reach_view::reach(__m128 const *direction) const
{
	__m128 vertex;
	support(direction, &vertex);
	__m128 product = _mm_mul_ps(vertex, *direction);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_y), product)));
	return dot + radius;
}
