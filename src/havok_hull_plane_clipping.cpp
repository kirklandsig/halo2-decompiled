// @flags /O2 /GL-
// The horizon search clips an interval using the signed distance of the new point
// from each face plane. The first vertex of the face serves as the plane origin.
#include <xmmintrin.h>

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
	__m128 const d = _mm_mul_ps(direction, _mm_sub_ps(*point, *origin));
	float t;
	_mm_store_ss(&t, _mm_add_ss(_mm_shuffle_ps(d, d, 0xaa), _mm_add_ss(_mm_shuffle_ps(d, d, 0x55), d)));
	int result = 1;
	if (t > *low)
	{
		if (t < *high)
		{
			*high = t;
		}
	}
	else
	{
		t += 1e-05f;
		if (t > *low)
		{
			*low = t;
		}
		result = 2;
	}
	if (*low >= *high)
	{
		result = 4;
	}
	return result;
}
