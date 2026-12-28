// @flags /O2 /GL-
// Havok expresses an inertia tensor in another frame. The tensor is a 3x3 matrix that describes
// a body's resistance to rotation. The function changes it in place by multiplying it on the left
// by a rotation and on the right by the transpose of that rotation.

#include "havok_constraint_builders.h"

// Rotates the tensor in place.
// The temporary holds the tensor times the transposed rotation until the final multiplication.
// @retail 0x2da9a0
void s_havok_rotation_matrix::havok_tensor_turn_by_rotation(hkRotation const *rotation)
{
	s_havok_rotation_matrix temporary;
	temporary.havok_rotation_multiply_by_transpose(&columns, rotation);
	havok_rotation_multiply(rotation, &temporary.columns);
}
