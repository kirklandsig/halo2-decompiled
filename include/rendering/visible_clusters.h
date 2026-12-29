/* The records of a search for visible clusters: its cameras, the clusters found and the view volumes that reach them.
   A cluster is a region of the level. A portal is an opening between two regions.
   A camera, light or shadow can find clusters through portals or within a sphere. A camera can also use the
   level's visibility bits. A portal search keeps the windows through which each camera sees each cluster. */

#ifndef VISIBLE_CLUSTERS_H
#define VISIBLE_CLUSTERS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "projection_outline.h"
#include "layout_checks.h"

/* The order of the planes in s_view_volume */
enum
{
	_frustum_plane_left = 0,
	_frustum_plane_right,
	_frustum_plane_bottom,
	_frustum_plane_top,
	_frustum_plane_near,
	_frustum_plane_far,
	k_view_volume_plane_count
};

enum
{
	k_view_volume_edge_count = 4,
	k_search_camera_limit = 6,
	k_visible_cluster_limit = 128,
	k_view_volume_limit = 512,
};

/* The space behind a window of the camera's view, or the whole view. The planes face outward.
   Only the portal search fills in cluster_position, plane_index and distance for each window.
   Projection uses s_view_frustum for named bounds and plane normals. The sphere test reads only
   the bounds and planes through s_sphere_frustum. */
struct s_view_volume
{
	long camera_index;
	long cluster_position;  /* place of its cluster in the collection's clusters */
	long plane_index;  /* portal plane in the level, or NONE */
	byte unknown0c[4];
	box2f rectangle;  /* on the plane at distance 1 from the camera */
	real distance;  /* nearest depth of the clipped portal, zero for the starting window */
	point3f corners[k_view_volume_edge_count + 1];  /* far top left, bottom left, top right, bottom right, then the eye */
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
	plane3f near_plane;  /* faces into the view. The volume uses its opposite. */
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

/* A visible cluster, with the run of view volumes through which each camera sees it. A sphere search supplies no
   volumes and clears only counts[0]. */
struct s_visible_cluster_volumes
{
	short index;  /* cluster index in the level */
	short counts[k_search_camera_limit];
	short heads[k_search_camera_limit];  /* first volume for each camera, meaningful only for a nonempty run */
};
CHECK_SIZE(s_visible_cluster_volumes, 0x1a);

/* What one search found: the visible clusters and all their view volumes. It also holds the cameras of the search.
   A portal search adds each cluster when it reaches the head of that cluster's window list.
   order gives the positions of the clusters sorted by their index in the level. */
struct s_visible_cluster_collection
{
	short camera_count;
	byte unknown02[2];
	s_planar_camera cameras[k_search_camera_limit];
	short cluster_count;
	s_visible_cluster_volumes clusters[k_visible_cluster_limit];
	byte unknown176e[2];
	long order[k_visible_cluster_limit];  /* positions in clusters */
	short volume_count;
	byte unknown1972[2];
	s_view_volume volumes[k_view_volume_limit];
};
CHECK_SIZE(s_visible_cluster_collection, 0x22974);
CHECK_OFFSET(s_visible_cluster_collection, cluster_count, 0xa6c);
CHECK_OFFSET(s_visible_cluster_collection, order, 0x1770);
CHECK_OFFSET(s_visible_cluster_collection, volumes, 0x1974);

#endif
