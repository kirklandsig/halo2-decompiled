// @flags /O2 /GL-
// The physics library expresses an inertia tensor in another frame. The tensor is a 3x3 matrix that describes
// a body's resistance to rotation. The function changes it in place by multiplying it on the left
// by a rotation and on the right by the transpose of that rotation.

#include "physlib_constraint_builders.h"

// Rotates the tensor in place.
// The temporary holds the tensor times the transposed rotation until the final multiplication.
// @retail 0x2da9a0
void s_physlib_rotation_matrix::physlib_tensor_turn_by_rotation(s_physlib_rotation const *rotation)
{
	s_physlib_rotation_matrix temporary;
	temporary.physlib_rotation_multiply_by_transpose(&columns, rotation);
	physlib_rotation_multiply(rotation, &temporary.columns);
}
