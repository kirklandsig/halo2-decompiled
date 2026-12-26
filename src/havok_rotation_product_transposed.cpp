// @flags /O2 /GL-
// Havok composes the left rotation with the inverse of the right rotation by transposing a copy.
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
	hkRotation field_0;
	void havok_rotation_multiply(hkRotation const *left, hkRotation const *right);
	void havok_rotation_multiply_by_transpose(hkRotation const *left, hkRotation const *right);
};

static inline void havok_swap_numbers(float &a, float &b)
{
	float t = a;
	a = b;
	b = t;
}

// @retail 0x2da930
void s_havok_rotation_matrix::havok_rotation_multiply_by_transpose(hkRotation const *left, hkRotation const *right)
{
	hkRotation transpose;
	transpose.m_col0.value = right->m_col0.value;
	transpose.m_col1.value = right->m_col1.value;
	transpose.m_col2.value = right->m_col2.value;
	float (*columns)[4] = (float (*)[4])&transpose;
	havok_swap_numbers(columns[1][0], columns[0][1]);
	havok_swap_numbers(columns[2][0], columns[0][2]);
	havok_swap_numbers(columns[2][1], columns[1][2]);
	havok_rotation_multiply(left, &transpose);
}
