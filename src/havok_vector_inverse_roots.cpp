// @flags /O2 /GL-
// The box overlap test uses reciprocal lengths to scale separations along the cross products of box edges.
#include <float.h>
#include <math.h>
#include <string.h>

// Each of x, y and z holds a squared length. Adding single-precision epsilon keeps the reciprocal
// square root finite even for parallel edges. The fourth component is cleared.
// @retail 0x305940
void __cdecl havok_vector_inverse_sqrt_xyz(float *vector)
{
	vector[0] = 1.0f / (float)sqrt(vector[0] + FLT_EPSILON);
	vector[1] = 1.0f / (float)sqrt(vector[1] + FLT_EPSILON);
	vector[2] = 1.0f / (float)sqrt(vector[2] + FLT_EPSILON);
	memset(vector + 3, 0, 4);
}
