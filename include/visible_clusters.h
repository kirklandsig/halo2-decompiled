/* A visibility search follows portals from a camera, a light or a shadow. For each cluster it keeps the
   volumes through which each camera can see the cluster. */

#ifndef VISIBLE_CLUSTERS_H
#define VISIBLE_CLUSTERS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "projection_outline.h"
#include "layout_checks.h"

enum
{
	k_view_volume_edge_count = 4,
	k_view_volume_plane_count = 6,
	k_search_camera_limit = 6,
	k_visible_cluster_limit = 128,
	k_view_volume_limit = 512,
};

/* The space that a camera sees through one portal, or all that it sees. The planes look outward. */
struct s_view_volume
{
	long camera_index;
	long cluster_index;  /* position in the collection */
	long plane_index;  /* portal plane in the level, or NONE */
	byte unknown0c[4];
	box2f rectangle;  /* on the plane at distance 1 from the camera */
	real distance;  /* depth of the portal in camera space, zero at the eye */
	point3f corners[k_view_volume_edge_count + 1];  /* four of the far plane and the camera */
	real bounds[3][2];  /* the lowest and the highest x, y and z */
	plane3f planes[k_view_volume_plane_count];  /* left, right, bottom, top, near, far */
	vector3f edges[k_view_volume_edge_count];  /* from the camera to the corners */
};
CHECK_SIZE(s_view_volume, 0x108);
CHECK_OFFSET(s_view_volume, distance, 0x20);
CHECK_OFFSET(s_view_volume, bounds, 0x60);
CHECK_OFFSET(s_view_volume, planes, 0x78);

/* A search camera for a player view or one projection of a light or shadow. Distances are in world units. */
struct s_planar_camera
{
	bool is_orthogonal;
	byte unknown01[3];
	transform4x3f inverse;  /* world to camera */
	transform4x3f matrix;  /* camera to world */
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

/* A visible cluster. For each camera it has a run of view volumes. */
struct s_visible_cluster_volumes
{
	short index;  /* cluster index in the level */
	short counts[k_search_camera_limit];
	short heads[k_search_camera_limit];  /* first volume for each camera, meaningful only for a nonempty run */
};
CHECK_SIZE(s_visible_cluster_volumes, 0x1a);

/* The query keeps clusters in discovery order and looks them up by level index through order. */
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
