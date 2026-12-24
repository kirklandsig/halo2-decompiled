// @flags /O2 /GL-
// Havok (third-party physics library): whether a direction, brought into an
// object's frame once and cached, and then back out, stays within a small
// angle of the original (a cosine under 0.98 reports true); entries with
// fewer than two uses always report true.
#include <xmmintrin.h>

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

struct s_havok_box_normal_cache
{
	__m128 direction;
	s_havok_turned_direction local;
	char unknown20[0x34];
	long uses;
	char unknown58;
	bool local_valid;
};

class c_havok_box_normal_test
{
public:
	char unknown0[0x70];
	c_query_transform transform;

	s_havok_normal_refresh_result havok_box_is_normal_stale(s_havok_box_normal_cache *entry);
};

// Reports a stale normal if fewer than two contacts remain or the normal dot product falls below 0.98.
// @retail 0x305a60
s_havok_normal_refresh_result c_havok_box_normal_test::havok_box_is_normal_stale(s_havok_box_normal_cache *entry)
{
	if (entry->uses < 2)
	{
		entry->local_valid = false;
		return s_havok_normal_refresh_result(true);
	}
	if (!entry->local_valid)
	{
		entry->local.inverse_rotate(&transform, &entry->direction);
		entry->local_valid = true;
	}
	__m128 p = entry->local.value;
	__m128 z = _mm_mul_ps(transform.axes[2], _mm_shuffle_ps(p, p, 0xaa));
	__m128 y = _mm_mul_ps(transform.axes[1], _mm_shuffle_ps(p, p, 0x55));
	__m128 x = _mm_mul_ps(transform.axes[0], _mm_shuffle_ps(p, p, 0x00));
	__m128 back = _mm_add_ps(_mm_add_ps(x, y), z);
	__m128 d = _mm_mul_ps(entry->direction, back);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(d, d, 0xaa), _mm_add_ss(_mm_shuffle_ps(d, d, 0x55), d)));
	return s_havok_normal_refresh_result(dot < 0.98f);
}
