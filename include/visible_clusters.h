/* What the search for visible clusters works with and finds: the cameras, the clusters that they see, and the view
   volumes through which they see them. visibility_find_clusters_through_portals (src/camera_observer_motion.cpp)
   fills it in. */

#ifndef VISIBLE_CLUSTERS_H
#define VISIBLE_CLUSTERS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "projection_outline.h"
#include "layout_checks.h"

/* The space that a camera sees through one portal, or all that it sees. The planes look outward. */
struct s_view_volume
{
	long camera_index;
	long cluster_index;
	long plane_index;
	byte unknown0c[4];
	box2f rectangle;  /* on the plane at distance 1 from the camera */
	real distance;
	point3f corners[5];  /* four of the far plane and the camera */
	real bounds[3][2];  /* the lowest and the highest x, y and z */
	plane3f planes[6];
	vector3f edges[4];  /* from the camera to the corners */
};
CHECK_SIZE(s_view_volume, 0x108);
CHECK_OFFSET(s_view_volume, distance, 0x20);
CHECK_OFFSET(s_view_volume, bounds, 0x60);
CHECK_OFFSET(s_view_volume, planes, 0x78);

/* A camera of the search: that of a player's view (planar_camera_from_view), or a light or a shadow, which shines
   like one (light_shape_build_projections). matrix goes from the camera to the world. */
struct s_planar_camera
{
	bool is_orthogonal;
	byte unknown01[3];
	transform4x3f inverse;
	transform4x3f matrix;
	bool has_near_plane;
	byte unknown6d[3];
	real near_distance;
	plane3f near_plane;
	bool has_far_plane;
	bool clips_far_segments;
	byte unknown86[2];
	real far_distance;
	bool is_valid;
	byte unknown8d[3];
	s_view_volume volume;
	s_projection_outline outline;  /* the corners of the view at distance 1 */
};
CHECK_SIZE(s_planar_camera, 0x1bc);
CHECK_OFFSET(s_planar_camera, matrix, 0x38);
CHECK_OFFSET(s_planar_camera, near_distance, 0x70);
CHECK_OFFSET(s_planar_camera, near_plane, 0x74);
CHECK_OFFSET(s_planar_camera, volume, 0x90);

enum
{
	k_search_camera_limit = 6,
	k_visible_cluster_limit = 128,
	k_view_volume_limit = 512,
};

/* A visible cluster. For each camera it has a run of view volumes. */
struct s_visible_cluster_volumes
{
	short index;
	short counts[k_search_camera_limit];
	short heads[k_search_camera_limit];
};
CHECK_SIZE(s_visible_cluster_volumes, 0x1a);

struct s_visible_cluster_collection
{
	short camera_count;
	byte unknown02[2];
	s_planar_camera cameras[k_search_camera_limit];
	short cluster_count;
	s_visible_cluster_volumes clusters[k_visible_cluster_limit];
	byte unknown176e[2];
	long order[k_visible_cluster_limit];  /* the places in clusters, sorted by the index of the cluster */
	short volume_count;
	byte unknown1972[2];
	s_view_volume volumes[k_view_volume_limit];
};
CHECK_SIZE(s_visible_cluster_collection, 0x22974);
CHECK_OFFSET(s_visible_cluster_collection, cluster_count, 0xa6c);
CHECK_OFFSET(s_visible_cluster_collection, order, 0x1770);
CHECK_OFFSET(s_visible_cluster_collection, volumes, 0x1974);

#endif
