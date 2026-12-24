// @flags /O2 /GL-
// Havok (third-party physics library): the supporting point of a pair of
// shapes (the second placed by a transform) along a direction: the first
// shape's point along it, the second's against it in its own frame, and that
// point placed in the first shape's frame.
#include <xmmintrin.h>

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];
#define havok_support_direction_sign_mask g_havok_vector_sign_mask

class c_havok_support_shape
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
	// the shape's point furthest along a direction
	virtual void support(__m128 const *direction, __m128 *out) const {}
};

// the first shape's point, the second's in its own frame, and that point in
// the first shape's frame
struct s_havok_shape_pair_support
{
	__m128 first;
	__m128 second;
	__m128 second_placed;
};

class c_havok_pair_support_query
{
public:
	__m128 axes[3];
	__m128 position;
	c_havok_support_shape *first;
	c_havok_support_shape *second;

	void havok_pair_get_support_points(__m128 const *direction, s_havok_shape_pair_support *out) const;
};

// Finds opposing support points on the two shapes and transforms the second point into the first frame.
// @retail 0x309300
void c_havok_pair_support_query::havok_pair_get_support_points(__m128 const *direction, s_havok_shape_pair_support *out) const
{
	first->support(direction, &out->first);
	__m128 const d = _mm_xor_ps(*direction, *(__m128 const *)havok_support_direction_sign_mask);
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 local = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(d, d, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(d, d, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(d, d, 0xaa)));
	second->support(&local, &out->second);
	__m128 const p = out->second;
	out->second_placed = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(axes[0], _mm_shuffle_ps(p, p, 0x00)),
		_mm_mul_ps(axes[1], _mm_shuffle_ps(p, p, 0x55))),
		_mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(p, p, 0xaa)), position));
}
