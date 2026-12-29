// @flags /O2 /arch:SSE /Gr
// The sphere test that the visibility query uses to check an item against the view frustums of a visible cluster.
// A cluster is a region of the level. A window is the whole camera view or the part left after clipping
// through openings between clusters. Its bounding rectangle defines a frustum stored as an s_view_volume.
// Each visible cluster has a separate run of view volumes for each camera.

#include "frustum_set.h"
#include "frustum_sphere_test.h"
#include "visible_clusters.h"
#include "layout_checks.h"

// Returns true if the bounds and planes of at least one frustum for this visible cluster
// cannot rule out contact with the sphere. contained means the sphere lies strictly inside
// the sides and far plane of such a frustum. It may cross the near plane.
// @retail 0x165010
bool frustum_set_test_sphere(
	s_visible_cluster_collection const *set, long cluster_position, point3f const *center, real radius, bool *contained)
{
	bool result = false;
	// Byte addressing keeps the original indexing of both arrays. Direct subscripts change the generated code.
	// The first lookup selects clusters[cluster_position].
	s_visible_cluster_volumes const *cluster = (s_visible_cluster_volumes const *)((byte const *)set +
		(long)offsetof(s_visible_cluster_collection, clusters)) + cluster_position;
	long camera_index;

	*contained = false;
	for (camera_index = 0; camera_index < set->camera_count; camera_index++)
	{
		long volume_offset;

		for (volume_offset = 0; volume_offset < cluster->counts[camera_index] && !*contained; volume_offset++)
		{
			long frustum_index = cluster->heads[camera_index] + volume_offset;
			// The sphere test reads just the bounds and planes of volumes[frustum_index].
			s_sphere_frustum const *frustum = (s_sphere_frustum const *)((byte const *)set +
				(long)offsetof(s_visible_cluster_collection, volumes) + frustum_index * (long)sizeof(s_view_volume));
			long classification = frustum_classify_sphere(frustum, center, radius);

			if (classification)
			{
				result = true;
				*contained = classification == _frustum_sphere_contained;
			}
		}
	}
	return result;
}
