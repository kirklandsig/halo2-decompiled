// @flags /O2 /GL-
// Havok rotates a tensor in place by multiplying it on the left by a rotation
// and on the right by the transpose of that rotation.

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
	void havok_rotation_multiply_by_transpose(hkRotation const *left, hkRotation const *right);
	void havok_tensor_turn_by_rotation(hkRotation const *rotation);
};

// The temporary holds the tensor times the transposed rotation until the final multiplication.
// @retail 0x2da9a0
void s_havok_rotation_matrix::havok_tensor_turn_by_rotation(hkRotation const *rotation)
{
	s_havok_rotation_matrix temporary;
	temporary.havok_rotation_multiply_by_transpose(&columns, rotation);
	havok_rotation_multiply(rotation, &temporary.columns);
}
