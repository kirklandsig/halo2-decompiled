// @flags /O2 /GL-
// Finds the axis-aligned bounds of a box that is turned and moved by a transform.
#include "physlib_matrix_compare.h"
#include <xmmintrin.h>
#include "physlib_box_transformed_bounds.h"
#include "physlib_query_transform.h"

enum
{
	k_physlib_box_axis_count = 3,
	k_physlib_vector_lane_count = 4
};

static __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[k_physlib_vector_lane_count] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};
extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[k_physlib_vector_lane_count];

// The three rotation columns precede the translation.
struct s_physlib_box_bounds_transform
{
	__m128 columns[k_physlib_box_axis_count];
	__m128 translation;
};

// Computes the lower and upper corners of the transformed box in out. The reach along each axis of the
// world is the sum of the absolute values of the three turned half extents, and the tolerance is added to it.
// get_bounds includes the box's rounding radius in tolerance. The order of the operations is there to match the
// original's code.
// @retail 0x2fe350
void __cdecl physlib_box_compute_transformed_bounds(void const *box_transform, const __m128 *half_extents, float tolerance, void *out)
{
	s_physlib_box_bounds_transform const *transform = (s_physlib_box_bounds_transform const *)box_transform;
	s_physlib_bounds *bounds = (s_physlib_bounds *)out;
	__m128 *upper = &bounds->upper;
	__m128 *lower = &bounds->lower;
	__m128 const extents = *half_extents;
	__m128 const absolute_mask = *(__m128 const *)g_physlib_vector_absolute_value_mask;
	__m128 z_term = transform->columns[2];
	__m128 const margin = _mm_set1_ps(tolerance);
	__m128 product = _mm_shuffle_ps(extents, extents, k_physlib_splat_z);
	product = _mm_mul_ps(product, z_term);
	__m128 x_term = _mm_shuffle_ps(extents, extents, k_physlib_splat_x);
	__m128 const extent_y = _mm_shuffle_ps(extents, extents, k_physlib_splat_y);
	z_term = _mm_and_ps(product, absolute_mask);
	z_term = _mm_add_ps(z_term, margin);
	product = _mm_and_ps(_mm_mul_ps(extent_y, transform->columns[1]), absolute_mask);
	x_term = _mm_and_ps(_mm_mul_ps(x_term, transform->columns[0]), absolute_mask);
	*upper = _mm_add_ps(_mm_add_ps(x_term, product), z_term);
	*lower = _mm_xor_ps(*upper, *(__m128 const *)g_physlib_vector_sign_mask);
	*upper = _mm_add_ps(*upper, transform->translation);
	*lower = _mm_add_ps(*lower, transform->translation);
}
