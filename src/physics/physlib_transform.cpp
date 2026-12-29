// @flags /O2 /arch:SSE /Gr

// Convert a game matrix to the physics library's three rotation columns and translation.

#include "base_definitions.h"
#include "real_math_types.h"
#include <xmmintrin.h>
#include "physlib_transform.h"

struct s_physlib_transform
{
	__m128 rotation[3];
	__m128 translation;
};

// Sets all four components of a physics library vector.
// The separate stores match the original's code.
static __forceinline void physlib_vector4_set(__m128 *vector, real x, real y, real z, real w)
{
	*(real volatile *)&vector->m128_f32[0] = x;
	*(real volatile *)&vector->m128_f32[1] = y;
	*(real volatile *)&vector->m128_f32[2] = z;
	*(real volatile *)&vector->m128_f32[3] = w;
}

// Copies the basis and position without applying the game matrix's scale.
// @retail 0x181f80
void physlib_transform_from_matrix(s_physlib_transform *transform, transform4x3f const *matrix)
{
	physlib_vector4_set(&transform->rotation[0], matrix->forward.i, matrix->forward.j, matrix->forward.k, 0.0f);
	physlib_vector4_set(&transform->rotation[1], matrix->left.i, matrix->left.j, matrix->left.k, 0.0f);
	physlib_vector4_set(&transform->rotation[2], matrix->up.i, matrix->up.j, matrix->up.k, 0.0f);
	transform->translation = _mm_set_ps(0.0f, matrix->position.z, matrix->position.y, matrix->position.x);
}
