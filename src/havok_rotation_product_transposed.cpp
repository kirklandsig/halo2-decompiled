// @flags /O2 /GL-
// Havok (third-party physics library): multiplies a 3x3 rotation of SSE
// columns by the transpose of another.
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
	void havok_rotation_multiply(hkRotation const *arg_0, hkRotation const *arg_1);
	void havok_rotation_multiply_by_transpose(hkRotation const *arg_0, hkRotation const *arg_1);
};

static inline void havok_swap_numbers(float &a, float &b)
{
	float t = a;
	a = b;
	b = t;
}

// Sets this matrix to the product of one matrix and the transpose of another.
// @retail 0x2da930
void s_havok_rotation_matrix::havok_rotation_multiply_by_transpose(hkRotation const *arg_0, hkRotation const *arg_1)
{
	hkRotation transpose;
	transpose.m_col0.value = arg_1->m_col0.value;
	transpose.m_col1.value = arg_1->m_col1.value;
	transpose.m_col2.value = arg_1->m_col2.value;
	float (*rows)[4] = (float (*)[4])&transpose;
	havok_swap_numbers(rows[1][0], rows[0][1]);
	havok_swap_numbers(rows[2][0], rows[0][2]);
	havok_swap_numbers(rows[2][1], rows[1][2]);
	havok_rotation_multiply(arg_0, &transpose);
}
