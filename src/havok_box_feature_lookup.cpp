// @flags /O2 /GL-
// Havok (third-party physics library): looks up a contact in the manifold of a pair of boxes by the pair of
// box features that touch.
#include "havok_box_manifold_entry.h"

// Tells whether the manifold already holds a contact of this pair of features.
// @retail 0x3058b0
s_havok_box_feature_result c_havok_box_feature_set::contains(const s_havok_box_feature_pair *pair) const
{
	for (int i = count - 1; i >= 0; i--)
	{
		if (entries[i].face_axis_or_first_edge == pair->face_axis_or_first_edge && entries[i].corner_or_edge == pair->corner_or_edge)
		{
			return s_havok_box_feature_result(true);
		}
	}
	return s_havok_box_feature_result(false);
}
