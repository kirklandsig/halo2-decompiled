// @flags /O2 /GL-
// Havok (third-party physics library): tells when two boxes have turned so far against each other that the
// shared normal of their contacts must be found again.
#include "havok_box_manifold_entry.h"
#include <xmmintrin.h>

#define k_havok_box_normal_drift_cosine 0.98f

// The caller in havok_box_pair_collision.cpp reserves four bytes and reads only this byte.
struct s_havok_normal_refresh_result
{
	bool value;

	s_havok_normal_refresh_result(bool value_)
	{
		value = value_;
	}
};

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

struct s_havok_turned_direction
{
	__m128 value;
	void inverse_rotate(const c_query_transform *matrix, const __m128 *direction);
};

// The refresh view also names the entries between the two cached normals and the contact count.
struct s_havok_box_normal_cache
{
	__m128 normal;
	s_havok_turned_direction local_normal;
	char unknown20[0x34];
	long count;
	char is_full;
	bool has_second_normal;
};

// The query of a pair of boxes. transform places the second box in the first box's frame.
class c_havok_box_normal_test
{
public:
	char unknown0[0x70];
	c_query_transform transform;

	s_havok_normal_refresh_result havok_box_is_normal_stale(s_havok_box_normal_cache *normal_cache);
};

// With fewer than two contacts, invalidates the saved normal and returns true. Otherwise saves
// the normal in the second box's frame if needed, then rotates it back into the first box's frame.
// A dot product below 0.98 means the normal has drifted by more than about 11 degrees.
// @retail 0x305a60
s_havok_normal_refresh_result c_havok_box_normal_test::havok_box_is_normal_stale(s_havok_box_normal_cache *normal_cache)
{
	if (normal_cache->count < k_havok_box_normal_cache_min_contacts)
	{
		normal_cache->has_second_normal = false;
		return s_havok_normal_refresh_result(true);
	}
	if (!normal_cache->has_second_normal)
	{
		normal_cache->local_normal.inverse_rotate(&transform, &normal_cache->normal);
		normal_cache->has_second_normal = true;
	}
	__m128 local_normal = normal_cache->local_normal.value;
	__m128 z = _mm_mul_ps(transform.axes[2], _mm_shuffle_ps(local_normal, local_normal, 0xaa));
	__m128 y = _mm_mul_ps(transform.axes[1], _mm_shuffle_ps(local_normal, local_normal, 0x55));
	__m128 x = _mm_mul_ps(transform.axes[0], _mm_shuffle_ps(local_normal, local_normal, 0x00));
	__m128 rotated_normal = _mm_add_ps(_mm_add_ps(x, y), z);
	__m128 product = _mm_mul_ps(normal_cache->normal, rotated_normal);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return s_havok_normal_refresh_result(dot < k_havok_box_normal_drift_cosine);
}
