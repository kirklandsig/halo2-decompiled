// @flags /O2 /arch:SSE /Gr
/* The test of a sphere against the view frustums that the visibility search found
   (s_visible_cluster_collection in camera_observer_motion.cpp). A section is a visible cluster there, and
   each camera is a group. */

#include "base_definitions.h"
#include "real_math_types.h"

struct s_sphere_frustum;
long frustum_classify_sphere(s_sphere_frustum const *frustum, point3f const *center, real radius);

/* how many frustums a section is seen through, and the first of them, for each group */
struct s_frustum_section_ranges
{
	short unknown0;
	short counts[6];
	short first_indices[6];
};

/* The sections follow at 0xa6e, the frustums, of 0x108 bytes each, at 0x1974. */
struct s_frustum_set_view
{
	short group_count;
	byte unknown2[0x1974 - 2];
};

// Tells whether a sphere touches any frustum of a section. contained tells whether one of them holds it
// wholly.
// @retail 0x165010
bool frustum_set_test_sphere(s_frustum_set_view const *set, long section_index, point3f const *center, real radius, bool *contained)
{
	bool result = false;
	s_frustum_section_ranges const *section = (s_frustum_section_ranges const *)((byte const *)set + 0xa6e) + section_index;
	long group;

	*contained = false;
	for (group = 0; group < set->group_count; group++)
	{
		long i;

		for (i = 0; i < section->counts[group] && !*contained; i++)
		{
			long frustum_index = section->first_indices[group] + i;
			s_sphere_frustum const *frustum = (s_sphere_frustum const *)((byte const *)set + 0x1974 + frustum_index * 0x108);
			long classification = frustum_classify_sphere(frustum, center, radius);

			if (classification)
			{
				result = true;
				*contained = classification == 2;
			}
		}
	}
	return result;
}
