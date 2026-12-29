// @flags /O2 /GL-
// The bounding box encloses all spheres after the body transform and includes the requested
// tolerance on every side. Each sphere vector holds its center in the first three floats
// and its radius in the fourth.

#include "sphere_set_shape.h"
#include "physlib_matrix_compare.h"
#include "physlib_shape_type_names.h"
#include "physlib_query_transform.h"

#define k_physlib_max_float 3.40282347e+38f

// @retail 0x2fc890
void c_sphere_set_shape::get_bounds(c_query_transform const *transform, float tolerance, s_physlib_bounds *out) const
{
	__m128 centres[k_physlib_multisphere_capacity];
	__m128 const *sphere = spheres;
	__m128 *centre = centres;
	for (int i = sphere_count - 1; i >= 0; i--)
	{
		__m128 const local_centre = *sphere;
		*centre = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(transform->axes[0], _mm_shuffle_ps(local_centre, local_centre, k_physlib_splat_x)),
			_mm_mul_ps(transform->axes[1], _mm_shuffle_ps(local_centre, local_centre, k_physlib_splat_y))),
			_mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(local_centre, local_centre, k_physlib_splat_z)),
				transform->position));
		sphere++;
		centre++;
	}
	__m128 lower = _mm_set1_ps(k_physlib_max_float);
	__m128 upper = _mm_set1_ps(-k_physlib_max_float);
	for (int j = 0; j < sphere_count; j++)
	{
		__m128 const radius = _mm_shuffle_ps(spheres[j], spheres[j], k_physlib_splat_w);
		lower = _mm_min_ps(lower, _mm_sub_ps(centres[j], radius));
		upper = _mm_max_ps(upper, _mm_add_ps(centres[j], radius));
	}
	__m128 const grow = _mm_set1_ps(tolerance);
	out->lower = _mm_sub_ps(lower, grow);
	out->upper = _mm_add_ps(upper, grow);
}
