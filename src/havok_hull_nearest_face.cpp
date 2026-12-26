// @flags /O2 /GL-
// The penetration hull selects the face with the smallest signed plane distance from the origin.

#include "havok_penetration_hull.h"

// Returns the face with the smallest signed plane distance from the origin.
// The list must contain at least one face. The first face wins a tie.
// Discarded faces stay in the array with their distance set to the largest finite float.
// @retail 0x309120
s_havok_hull_face_distance *c_havok_hull_face_list::havok_hull_find_nearest_face() const
{
	s_havok_hull_face_distance *entry = entries;
	float smallest = entry->value;
	s_havok_hull_face_distance *best = entry;
	for (long i = count - 2; i >= 0; i--)
	{
		entry++;
		float const distance = entry->value;
		if (distance < smallest)
		{
			smallest = distance;
			best = entry;
		}
	}
	return best;
}
