// @flags /O2 /GL-
// Havok composes two 3x3 rotations by applying the left matrix to each column of the right matrix.
// The destination must be separate from the left matrix.
#include <xmmintrin.h>

struct hkVector4
{
	__m128 value;
};

struct hkRotation
{
	hkVector4 m_col0;
	hkVector4 m_col1;
	hkVector4 m_col2;
};

struct s_havok_rotation_matrix
{
	hkRotation columns;
	void havok_rotation_multiply(hkRotation const *left, hkRotation const *right);
};

static inline void havok_rotate_by_matrix_columns(hkVector4 &out, const hkVector4 *m, const __m128 &p)
{
	out.value = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(m[0].value, _mm_shuffle_ps(p, p, 0x00)),
		_mm_mul_ps(m[1].value, _mm_shuffle_ps(p, p, 0x55))),
		_mm_mul_ps(m[2].value, _mm_shuffle_ps(p, p, 0xaa)));
}

// @retail 0x2da8c0
void s_havok_rotation_matrix::havok_rotation_multiply(hkRotation const *left, hkRotation const *right)
{
	hkVector4 *out = &columns.m_col0;
	const hkVector4 *in = &right->m_col0;
	for (int i = 0; i < 3; i++)
	{
		havok_rotate_by_matrix_columns(out[i], &left->m_col0, in[i].value);
	}
}
