// @flags /O2 /GL-
// Each face test classifies the face and narrows the distance interval for the horizon search.
// The horizon is the boundary between faces the new point replaces and faces that stay.
// The interval is the range of distance thresholds that can still tell these two groups apart. The new point's
// signed distance from the plane exceeds the threshold for a replaced face. It is at or below the threshold
// for a face that stays.
// The first vertex of the face serves as the plane origin.
#include "physlib_matrix_compare.h"
#include "physlib_penetration_hull.h"

#define k_physlib_hull_plane_margin 1e-05f

// Narrows the distance interval and returns the mark for this face.
// If the new point's signed distance from the plane exceeds the lower bound, the mark
// is above_low. The search follows these faces. Their smallest distance sets the upper bound.
// Otherwise the mark is not_above_low. Each such neighbor supplies a boundary edge.
// Its distance plus the plane margin can raise the lower bound.
// If the bounds meet or cross, the mark is empty_interval and the search fails.
// @retail 0x30a770
int c_physlib_hull_clipping_plane::physlib_hull_clip_projection_interval(__m128 const *point, float *low,
	float *high) const
{
	__m128 const dot_terms = _mm_mul_ps(direction, _mm_sub_ps(*point, *origin));
	float projection;
	_mm_store_ss(&projection, _mm_add_ss(
		_mm_shuffle_ps(dot_terms, dot_terms, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(dot_terms, dot_terms, k_physlib_splat_y), dot_terms)));
	int result = _physlib_hull_face_mark_above_low;
	if (projection > *low)
	{
		if (projection < *high)
		{
			*high = projection;
		}
	}
	else
	{
		projection += k_physlib_hull_plane_margin;
		if (projection > *low)
		{
			*low = projection;
		}
		result = _physlib_hull_face_mark_not_above_low;
	}
	if (*low >= *high)
	{
		result = _physlib_hull_face_mark_empty_interval;
	}
	return result;
}
