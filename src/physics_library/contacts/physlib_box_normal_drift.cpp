// @flags /O2 /GL-
// Tells when two boxes have turned so far against each other that the shared normal of their contacts must be found
// again.
#include "physlib_matrix_compare.h"
#include "physlib_box_manifold.h"
#include <xmmintrin.h>

#define k_physlib_box_normal_drift_cosine 0.98f

// The normal test reads the two cached normals of c_physlib_box_contact_manifold as vectors.
struct s_physlib_box_normal_cache
{
	__m128 normal;
	s_physlib_turned_direction local_normal;
	char unknown20[0x34];
	long count;
	char is_full;
	bool has_second_normal;
};

// Returns true when the pair needs a new shared normal. With fewer than two contacts it
// invalidates the normal saved in the second box's frame and returns true. Otherwise it
// saves the normal in that frame if needed and rotates it back into the first box's frame.
// A dot product below 0.98 with the first box's saved normal means the two differ by more
// than about 11 degrees and the caller needs a new normal.
// @retail 0x305a60
s_physlib_normal_refresh_result c_physlib_box_normal_test::physlib_box_is_normal_stale(s_physlib_box_normal_cache *normal_cache)
{
	if (normal_cache->count < k_physlib_box_normal_cache_min_contacts)
	{
		normal_cache->has_second_normal = false;
		return s_physlib_normal_refresh_result(true);
	}
	if (!normal_cache->has_second_normal)
	{
		normal_cache->local_normal.inverse_rotate(&relative_transform, &normal_cache->normal);
		normal_cache->has_second_normal = true;
	}
	__m128 local_normal = normal_cache->local_normal.value;
	__m128 z = _mm_mul_ps(relative_transform.axes[2], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_z));
	__m128 y = _mm_mul_ps(relative_transform.axes[1], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_y));
	__m128 x = _mm_mul_ps(relative_transform.axes[0], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_x));
	__m128 rotated_normal = _mm_add_ps(_mm_add_ps(x, y), z);
	__m128 product = _mm_mul_ps(normal_cache->normal, rotated_normal);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
	return s_physlib_normal_refresh_result(dot < k_physlib_box_normal_drift_cosine);
}
