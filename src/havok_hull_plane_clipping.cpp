// @flags /O2 /GL-
// The horizon search clips an interval using the signed distance of the new point
// from each face plane. The first vertex of the face serves as the plane origin.
#include <xmmintrin.h>

enum
{
	_havok_hull_face_mark_above_low = 1,
	_havok_hull_face_mark_not_above_low = 2,
	_havok_hull_face_mark_empty_interval = 4
};

enum
{
	k_shuffle_yyyy = 0x55,
	k_shuffle_zzzz = 0xaa
};

#define k_havok_hull_plane_margin 1e-05f

class c_havok_hull_clipping_plane
{
public:
	__m128 direction;
	long field_10;
	__m128 const *origin;

	int havok_hull_clip_projection_interval(__m128 const *point, float *low, float *high) const;
};

// A projection above the lower bound can lower the upper bound (result 1). Otherwise the lower
// bound can rise to the projection plus 0.00001 (result 2). An empty interval always returns 4.
// @retail 0x30a770
int c_havok_hull_clipping_plane::havok_hull_clip_projection_interval(__m128 const *point, float *low, float *high) const
{
	__m128 const dot_terms = _mm_mul_ps(direction, _mm_sub_ps(*point, *origin));
	float projection;
	_mm_store_ss(&projection, _mm_add_ss(_mm_shuffle_ps(dot_terms, dot_terms, k_shuffle_zzzz), _mm_add_ss(_mm_shuffle_ps(dot_terms, dot_terms, k_shuffle_yyyy), dot_terms)));
	int result = _havok_hull_face_mark_above_low;
	if (projection > *low)
	{
		if (projection < *high)
		{
			*high = projection;
		}
	}
	else
	{
		projection += k_havok_hull_plane_margin;
		if (projection > *low)
		{
			*low = projection;
		}
		result = _havok_hull_face_mark_not_above_low;
	}
	if (*low >= *high)
	{
		result = _havok_hull_face_mark_empty_interval;
	}
	return result;
}
