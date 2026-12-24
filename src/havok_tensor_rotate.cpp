// @flags /O2 /GL-
// Havok (third-party physics library): a rotation's product of itself by the
// transpose of another, then by that other again, through a temporary.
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
	void havok_rotation_multiply(hkRotation const *arg_0, hkRotation const *arg_1);
	void havok_rotation_multiply_by_transpose(hkRotation const *arg_0, hkRotation const *arg_1);
	void havok_tensor_turn_by_rotation(hkRotation const *arg_0);
};

// Multiplies this matrix by a rotation on the left and by its transpose on the right.
// @retail 0x2da9a0
void s_havok_rotation_matrix::havok_tensor_turn_by_rotation(hkRotation const *arg_0)
{
	s_havok_rotation_matrix temporary;
	temporary.havok_rotation_multiply_by_transpose(&columns, arg_0);
	havok_rotation_multiply(arg_0, &temporary.columns);
}
