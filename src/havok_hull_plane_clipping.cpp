// @flags /O2 /GL-
// Each face test classifies the face and narrows the distance interval for the horizon search.
// The horizon is the boundary between faces the new point replaces and faces that stay.
// The first vertex of the face serves as the plane origin.
#include "havok_matrix_compare.h"
#include "havok_penetration_hull.h"

#define k_havok_hull_plane_margin 1e-05f

// Classifies the face by the new point's signed distance from its plane.
// The search follows faces above the lower bound. Their smallest distance sets the upper bound.
// Each remaining neighbor supplies a boundary edge. Its distance plus the plane margin
// can raise the lower bound.
// An empty interval ends the search with failure.
// @retail 0x30a770
int c_havok_hull_clipping_plane::havok_hull_clip_projection_interval(__m128 const *point, float *low, float *high) const
{
	__m128 const dot_terms = _mm_mul_ps(direction, _mm_sub_ps(*point, *origin));
	float projection;
	_mm_store_ss(&projection, _mm_add_ss(
		_mm_shuffle_ps(dot_terms, dot_terms, k_havok_splat_z),
		_mm_add_ss(_mm_shuffle_ps(dot_terms, dot_terms, k_havok_splat_y), dot_terms)));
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
