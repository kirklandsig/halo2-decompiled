// @flags /O2 /GL-
// The box overlap test uses reciprocal lengths to scale separations along the cross products of box edges.
#include <float.h>
#include <math.h>
#include <string.h>

// Replaces the squared lengths in x, y and z with their reciprocal square roots and clears
// the fourth component. Each calculation adds single-precision epsilon to the squared length
// before taking the square root. This keeps the result finite even for parallel edges.
// @retail 0x305940
void __cdecl physlib_vector_inverse_sqrt_xyz(float *vector)
{
	vector[0] = 1.0f / (float)sqrt(vector[0] + FLT_EPSILON);
	vector[1] = 1.0f / (float)sqrt(vector[1] + FLT_EPSILON);
	vector[2] = 1.0f / (float)sqrt(vector[2] + FLT_EPSILON);
	memset(vector + 3, 0, sizeof(float));
}
