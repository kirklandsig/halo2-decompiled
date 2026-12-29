// @flags /O2 /arch:SSE /Gr
/* The geometry of view frustums: building one behind a rectangle of a camera, and projecting spheres, line
   segments and other frustums onto a view. A frustum here starts as a pyramid with the eye at its tip.
   For the projection of a frustum, start at frustum_project_onto_view. */

#include "angles.h"
#include "projection_storage.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "real_math_types.h"
#include "visible_clusters.h"
#include "normalize3d.h"
#include "globals.h"
#include "matrix_transform.h"
#include <stdarg.h>
#include <string.h>
#include <math.h>

#include "vector_products.h"
#include "frustum_projection.h"
#include "box3f_points_and_edges.h"
#include "matrix_products.h"
#include "vector_magnitudes.h"
#include "collision_queries.h"
#include "object_transforms.h"
#include "polygon2d_geometry.h"
#include "shader_external_vector.h"

/* The points of a frustum's pyramid, in the order of s_view_frustum::corners: the four far corners and the eye. */
enum
{
	_pyramid_top_left = 0,
	_pyramid_bottom_left,
	_pyramid_top_right,
	_pyramid_bottom_right,
	_pyramid_tip
};

/* A portal is an opening between two clusters. Behind it a frustum has four far corners and four corners
   found by intersecting rays with the portal plane. A parallel ray gives the eye instead.
   Its 12 edges give 24 endpoints. Each edge that survives clipping gives two projected points.
   frustum_project_onto_view needs at least two such edges. */
enum
{
	k_pyramid_edge_count = 8,
	k_frustum_box_point_count = 8,
	k_frustum_box_edge_count = 12,
	k_frustum_maximum_segment_points = 24,
	k_frustum_minimum_projected_points = 4,
	k_maximum_clip_segments = 16,
	k_maximum_clip_points = 32
};

enum
{
	_clip_plane_near = 0,
	_clip_plane_far,
	k_clip_plane_count
};

#define k_frustum_corner_count 4
#define k_pyramid_point_count 5
#define k_projection_bound_limit 10000.0f
#define k_projection_minimum_depth 1.52588e-5f
#define k_frustum_plane_tolerance 0.01f
#define k_real_epsilon 0.0001f

/* The empty bounds, which a search for bounds starts from and widens to include each point. */
extern s_bounds3d g_math_empty_bounds;
s_bounds3d *g_real_math_empty_bounds3d = &g_math_empty_bounds;

/* Moves a point by a matrix: scales it, turns it and adds the translation. */
static void transform_point(const transform4x3f *matrix, const point3f *point, point3f *out)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	out->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

// Projects a sphere onto a view and writes the bounds of its picture at unit depth. Returns false and leaves
// the bounds unchanged if the sphere lies wholly behind the eye.
// The x and y bounds are each found in the plane of that axis and camera z, where the sphere is a circle.
// A bound is the tangent of the angle between the view direction and a line from the eye that just touches
// the circle. An angle past 90 degrees on either side gives a bound of -10000 or 10000. Both of these bounds
// apply if the eye lies in or on the circle. The depth range uses camera z, capped at -1.52588e-5.
// @retail 0x1650a0
bool view_project_sphere(const s_planar_camera_view *view, const point3f *center, s_bounds3d *bounds, real radius)
{
	bool result = true;
	point3f camera_point;
	transform_point(&view->inverse, center, &camera_point);
	if (camera_point.z > radius)
		result = false;
	else
	{
		long axis = 0;
		real z_squared = camera_point.z * camera_point.z;
		s_bounds3d projected_bounds;
		real *axis_bounds = &projected_bounds.x0;
		for (; axis < 2; axis++)
		{
			real distance = (real)sqrt(camera_point.n[axis] * camera_point.n[axis] + z_squared);
			if (radius >= distance)
			{
				axis_bounds[axis * 2] = -k_projection_bound_limit;
				axis_bounds[axis * 2 + 1] = k_projection_bound_limit;
			}
			else
			{
				real half_angle = (real)asin(radius / distance);
				real center_angle = (real)atan2(camera_point.n[axis], -camera_point.z);
				real low_angle = center_angle - half_angle;
				if (low_angle < -k_half_pi)
					axis_bounds[axis * 2] = -k_projection_bound_limit;
				else
					axis_bounds[axis * 2] = (real)tan(low_angle);
				real high_angle = center_angle + half_angle;
				if (high_angle > k_half_pi)
					axis_bounds[axis * 2 + 1] = k_projection_bound_limit;
				else
					axis_bounds[axis * 2 + 1] = (real)tan(high_angle);
			}
		}
		real minimum_z = camera_point.z - radius;
		projected_bounds.z0 = minimum_z > -k_projection_minimum_depth ? -k_projection_minimum_depth : minimum_z;
		real maximum_z = camera_point.z + radius;
		projected_bounds.z1 = maximum_z > -k_projection_minimum_depth ? -k_projection_minimum_depth : maximum_z;
		*bounds = projected_bounds;
	}
	return result;
}

/* A point lies on the plane if its dot product with normal equals d. Callers of ray_get_plane_parameter
   cast plane3f and s_bsp3d_plane to this common layout. */
struct s_plane
{
	vector3f normal;
	real d;
};

/* The frustum that this file builds and projects: s_view_volume of visible_clusters.h, with named bounds and s_plane
   normals. The sphere test uses just the bounds and planes in s_sphere_frustum. The far corners run top left,
   bottom left, top right, bottom right, followed by the eye. */
struct s_view_frustum
{
	long camera_index;
	long cluster_index;
	long plane_index;
	byte unknown0c[4];
	box2f rectangle;
	real distance;
	point3f corners[k_pyramid_point_count];
	s_bounds3d bounds;
	s_plane planes[k_view_volume_plane_count];
	vector3f edges[k_frustum_corner_count];
};
CHECK_SIZE(s_view_frustum, sizeof(s_view_volume));
CHECK_OFFSET(s_view_frustum, bounds, offsetof(s_view_volume, bounds));
CHECK_OFFSET(s_view_frustum, planes, offsetof(s_view_volume, planes));

/* The camera that a frustum is built from: s_planar_camera of visible_clusters.h, with names for just the
   fields that frustum_build_from_camera reads. Its matrix goes from camera to world space.
   If has_near_plane is set, near_plane is in world space and faces into the view. Without it the near plane
   goes through the eye. The far plane is far_distance in front of the eye. */
struct s_frustum_camera_view
{
	byte camera_flags_and_world_to_camera[0x38];
	transform4x3f matrix;
	bool has_near_plane;
	byte padding_and_near_distance[7];
	s_plane near_plane;
	byte far_clip_flags_and_padding[4];
	real far_distance;
};

bool g_frustum_plane_error_warn_once = true;

/* Moves a plane by a matrix, here from camera to world space. Rotates the normal, scales the plane distance and adds
   the translation along the rotated normal. This version serves the left, near and far planes. The two below do the
   same for the others. They read the values in another way or add them in another order to match the original's
   code. */
PRIVATE inline void plane_transform_by_matrix(transform4x3f const *matrix, s_plane const *source, s_plane *plane)
{
	matrix_transform_vector(matrix, &source->normal, &plane->normal);
	real scale = matrix->scale;
	real x = matrix->position.x;
	real y = matrix->position.y;
	real z = matrix->position.z;
	real i = plane->normal.i;
	real j = plane->normal.j;
	real k = plane->normal.k;
	real distance = y * j;
	distance += source->d * scale;
	distance += z * k;
	distance += x * i;
	plane->d = distance;
}

/* This version transforms the right plane. */
PRIVATE inline void plane_transform_by_reference(transform4x3f const *matrix, s_plane const *source, s_plane *plane)
{
	matrix_transform_vector(matrix, &source->normal, &plane->normal);
	point3f const *position = &matrix->position;
	vector3f const *normal = &plane->normal;
	real scale = matrix->scale;
	real distance = position->y * normal->j;
	distance += source->d * scale;
	distance += position->z * normal->k;
	distance += position->x * normal->i;
	plane->d = distance;
}

/* This version transforms the top and bottom planes. */
PRIVATE inline void plane_transform_vertical(transform4x3f const *matrix, s_plane const *source, s_plane *plane)
{
	matrix_transform_vector(matrix, &source->normal, &plane->normal);
	point3f const *position = &matrix->position;
	vector3f const *normal = &plane->normal;
	real scale = matrix->scale;
	real distance = position->z * normal->k;
	distance += position->y * normal->j;
	distance += source->d * scale;
	distance += position->x * normal->i;
	plane->d = distance;
}

/* Returns how far a point lies from a plane, on either side of it. */
PRIVATE inline real plane_get_absolute_distance(s_plane const *plane, point3f const *point)
{
	return (real)fabs(plane->normal.k * point->z + plane->normal.j * point->y + plane->normal.i * point->x - plane->d);
}

// Builds the frustum behind a rectangle of the camera's picture, given at a depth of 1.
// Returns false and builds nothing if the rectangle is empty.
// Builds the corners, bounds, planes and edge directions. The plane checks do not change the result.
// Leaves cluster_index, plane_index and distance to the caller.
// @retail 0x163db0
bool frustum_build_from_camera(s_frustum_camera_view const *camera, long camera_index, box2f const *rectangle, s_view_frustum *result)
{
	bool valid = false;
	if (rectangle->x1 > rectangle->x0 && rectangle->y1 > rectangle->y0)
	{
		// Build the four far corners and the eye in world space, then bound them.
		point3f *points = &result->corners[_pyramid_top_left];
		box2f const *rect = &result->rectangle;
		result->rectangle = *rectangle;
		result->camera_index = camera_index;
		real depth = camera->far_distance;
		real x0 = rect->x0 * depth;
		real x1 = rect->x1 * depth;
		real y0 = rect->y0 * depth;
		real y1 = rect->y1 * depth;
		real_point3d_set(&result->corners[_pyramid_bottom_left], x0, y0, 0.0f - camera->far_distance);
		real_point3d_set(&result->corners[_pyramid_bottom_right], x1, y0, 0.0f - camera->far_distance);
		real_point3d_set(points, x0, y1, 0.0f - camera->far_distance);
		real_point3d_set(&result->corners[_pyramid_top_right], x1, y1, 0.0f - camera->far_distance);
		matrix4x3_apply_to_point_array(&camera->matrix, k_frustum_corner_count, points, points);
		result->corners[_pyramid_tip] = camera->matrix.position;
		result->bounds = *g_real_math_empty_bounds3d;
		// A box3f stores the same three pairs of bounds.
		box3f_include_points((box3f *)&result->bounds, k_pyramid_point_count, result->corners);

		// Build the four outward-facing side planes and transform them into world space.
		vector3f_assign(&result->planes[_frustum_plane_left].normal, -1.0f, 0.0f, 0.0f - result->rectangle.x0);
		vector3f_normalize_get_length(&result->planes[_frustum_plane_left].normal);
		result->planes[_frustum_plane_left].d = 0.0f;
		plane_transform_by_matrix(&camera->matrix, &result->planes[_frustum_plane_left], &result->planes[_frustum_plane_left]);
		vector3f_assign(&result->planes[_frustum_plane_right].normal, 1.0f, 0.0f, result->rectangle.x1);
		vector3f_normalize_get_length(&result->planes[_frustum_plane_right].normal);
		result->planes[_frustum_plane_right].d = 0.0f;
		plane_transform_by_reference(&camera->matrix, &result->planes[_frustum_plane_right], &result->planes[_frustum_plane_right]);
		vector3f_assign(&result->planes[_frustum_plane_bottom].normal, 0.0f, -1.0f, 0.0f - result->rectangle.y0);
		vector3f_normalize_get_length(&result->planes[_frustum_plane_bottom].normal);
		result->planes[_frustum_plane_bottom].d = 0.0f;
		plane_transform_vertical(&camera->matrix, &result->planes[_frustum_plane_bottom], &result->planes[_frustum_plane_bottom]);
		vector3f_assign(&result->planes[_frustum_plane_top].normal, 0.0f, 1.0f, result->rectangle.y1);
		vector3f_normalize_get_length(&result->planes[_frustum_plane_top].normal);
		result->planes[_frustum_plane_top].d = 0.0f;
		plane_transform_vertical(&camera->matrix, &result->planes[_frustum_plane_top], &result->planes[_frustum_plane_top]);

		// Build the outward-facing near and far planes.
		if (camera->has_near_plane)
		{
			result->planes[_frustum_plane_near].normal.i = 0.0f - camera->near_plane.normal.i;
			result->planes[_frustum_plane_near].normal.j = 0.0f - camera->near_plane.normal.j;
			result->planes[_frustum_plane_near].normal.k = 0.0f - camera->near_plane.normal.k;
			result->planes[_frustum_plane_near].d = 0.0f - camera->near_plane.d;
		}
		else
		{
			vector3f_assign(&result->planes[_frustum_plane_near].normal, 0.0f, 0.0f, 1.0f);
			result->planes[_frustum_plane_near].d = 0.0f;
			plane_transform_by_matrix(&camera->matrix, &result->planes[_frustum_plane_near], &result->planes[_frustum_plane_near]);
		}
		vector3f_assign(&result->planes[_frustum_plane_far].normal, 0.0f, 0.0f, -1.0f);
		result->planes[_frustum_plane_far].d = camera->far_distance;
		plane_transform_by_matrix(&camera->matrix, &result->planes[_frustum_plane_far], &result->planes[_frustum_plane_far]);

		// Keep the full edge lengths so a ray parameter of 1 reaches the far corner.
		vector3d_from_points3d(&result->corners[_pyramid_tip], &result->corners[_pyramid_top_left],
			&result->edges[_pyramid_top_left]);
		vector3d_from_points3d(&result->corners[_pyramid_tip], &result->corners[_pyramid_bottom_left],
			&result->edges[_pyramid_bottom_left]);
		vector3d_from_points3d(&result->corners[_pyramid_tip], &result->corners[_pyramid_top_right],
			&result->edges[_pyramid_top_right]);
		vector3d_from_points3d(&result->corners[_pyramid_tip], &result->corners[_pyramid_bottom_right],
			&result->edges[_pyramid_bottom_right]);

		/* Checks that each corner lies on its three planes and the eye on the four sides. The messages are
		   not shown: a failure only clears g_frustum_plane_error_warn_once. */
		char const *error = NULL;
		if (!(plane_get_absolute_distance(&result->planes[_frustum_plane_left],
				&result->corners[_pyramid_bottom_left]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_bottom],
				&result->corners[_pyramid_bottom_left]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_far],
				&result->corners[_pyramid_bottom_left]) < k_frustum_plane_tolerance))
			error = "_pyramid_bottom_left world-vertex off planes";
		if (!(plane_get_absolute_distance(&result->planes[_frustum_plane_right],
				&result->corners[_pyramid_bottom_right]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_bottom],
				&result->corners[_pyramid_bottom_right]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_far],
				&result->corners[_pyramid_bottom_right]) < k_frustum_plane_tolerance))
			error = "_pyramid_bottom_right world-vertex off planes";
		if (!(plane_get_absolute_distance(&result->planes[_frustum_plane_left],
				&result->corners[_pyramid_top_left]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_top],
				&result->corners[_pyramid_top_left]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_far],
				&result->corners[_pyramid_top_left]) < k_frustum_plane_tolerance))
			error = "_pyramid_top_left world-vertex off planes";
		if (!(plane_get_absolute_distance(&result->planes[_frustum_plane_right],
				&result->corners[_pyramid_top_right]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_top],
				&result->corners[_pyramid_top_right]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_far],
				&result->corners[_pyramid_top_right]) < k_frustum_plane_tolerance))
			error = "_pyramid_top_right world-vertex off planes";
		if (!(plane_get_absolute_distance(&result->planes[_frustum_plane_left],
				&result->corners[_pyramid_tip]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_right],
				&result->corners[_pyramid_tip]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_bottom],
				&result->corners[_pyramid_tip]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_top],
				&result->corners[_pyramid_tip]) < k_frustum_plane_tolerance))
			error = "_pyramid_tip world-vertex off planes";
		if (g_frustum_plane_error_warn_once && error)
			g_frustum_plane_error_warn_once = false;
		valid = true;
	}
	return valid;
}

/* The window that a projection is trimmed to: s_view_volume of visible_clusters.h, with names for just its
   rectangle and its distance, the nearest depth of the window. This distance sets the near clip
   margin, with a minimum of 1.52588e-5. The camera volume's distance adds to that margin. */
struct s_projection_clip_bounds
{
	byte volume_indices_and_padding[0x10];
	real x0, x1, y0, y1;
	real distance;
};

/* Returns the ray parameter at a plane, which tells how far along the ray the plane lies: 0 is the origin and
   1 the end of the supplied vector. A parallel ray gives zero.
   To find the intersection, the callers add the vector times this parameter to the origin. They cast
   the points to vectors because vector3f_add_scaled takes vectors. */
PRIVATE inline real ray_get_plane_parameter(point3f const *origin, vector3f const *direction,
	s_plane const *plane)
{
	real dot = direction->i * plane->normal.i + direction->j * plane->normal.j + direction->k * plane->normal.k;
	real parameter;
	if (dot != 0.0f)
	{
		real offset = origin->y * plane->normal.j + origin->z * plane->normal.k;
		offset += plane->normal.i * origin->x;
		parameter = (offset - plane->d) * (-1.0f / dot);
	}
	else
		parameter = 0.0f;
	return parameter;
}

// Projects a frustum onto a view and writes the bounds of its picture. Trims only x and y to the clip rectangle.
// Returns true if at least two frustum edges survive clipping and their bounds touch or overlap the rectangle.
// The optional convex hull is the smallest convex outline around the projected points before trimming.
// The projection uses the eight edges of the source pyramid when plane_index is NONE.
// Otherwise plane_index names the plane of a portal, an opening between two rooms of the level.
// The four rays from the eye give four new corners on that plane. The projection uses the two
// four-sided outlines and the four edges joining them. It does not check whether the intersections
// lie between the eye and the far corners.
// @retail 0x1648d0
bool frustum_project_onto_view(s_view_frustum const *source, s_planar_camera_view *view,
	s_projection_clip_bounds const *clip, s_projected_frustum *result, bool make_hull)
{
	bool success = false;
	/* The two arguments are used through pointers to match the original's code. */
	s_projection_clip_bounds const * *clip_reference = &clip;
	s_planar_camera_view * *view_reference = &view;

	/* Indices 0..3 are the far corners. The pyramid uses 4 for the eye and the box uses 4..7 for the
	   corresponding intersections with the portal plane. */
	long pyramid_edges[k_pyramid_edge_count][2] = {
		{0, 1}, {1, 3}, {3, 2}, {2, 0},
		{4, 0}, {4, 1}, {4, 2}, {4, 3} };
	long box_edges[k_frustum_box_edge_count][2] = {
		{0, 1}, {1, 3}, {3, 2}, {2, 0},
		{4, 5}, {5, 7}, {7, 6}, {6, 4},
		{4, 0}, {5, 1}, {6, 2}, {7, 3} };

	point3f points[k_frustum_box_point_count];
	long (*edges)[2];
	long edge_count;
	if (source->plane_index != NONE)
	{
		s_plane const *plane = (s_plane const *)&g_loaded_level_section->bsp->planes[source->plane_index];
		for (long i = 0; i < k_frustum_corner_count; i++)
		{
			real fraction = ray_get_plane_parameter(&source->corners[_pyramid_tip], &source->edges[i], plane);
			points[i] = source->corners[i];
			vector3f_add_scaled((vector3f const *)&source->corners[_pyramid_tip],
				&source->edges[i], fraction, (vector3f *)&points[i + k_frustum_corner_count]);
		}
		edge_count = k_frustum_box_edge_count;
		edges = box_edges;
	}
	else
	{
		memcpy(points, source->corners, k_pyramid_point_count * sizeof(point3f));
		edge_count = k_pyramid_edge_count;
		edges = pyramid_edges;
	}

	// Expand the edge indices into endpoint pairs for clipping.
	long point_count = 0;
	real margin = k_projection_minimum_depth > (*clip_reference)->distance ? k_projection_minimum_depth : (*clip_reference)->distance;
	s_bounds3d bounds = *g_real_math_empty_bounds3d;
	point3f segments[k_frustum_maximum_segment_points];
	point3f projected[k_frustum_maximum_segment_points];
	short projected_count;
	for (long i = 0; i < edge_count; ++i)
	{
		segments[point_count++] = points[edges[i][0]];
		segments[point_count++] = points[edges[i][1]];
	}
	view_clip_and_project_segments((*view_reference), margin, segments, point_count,
		projected, &projected_count, &bounds, true, true);

	result->bounds = *g_real_math_empty_bounds3d;
	result->unused_bounds = *g_real_math_empty_bounds3d;
	result->hull_count = 0;
	if (projected_count >= k_frustum_minimum_projected_points)
	{
		box2f clipped;
		clipped.x0 = bounds.x0 > (*clip_reference)->x0 ? bounds.x0 : (*clip_reference)->x0;
		clipped.x1 = bounds.x1 > (*clip_reference)->x1 ? (*clip_reference)->x1 : bounds.x1;
		clipped.y0 = bounds.y0 > (*clip_reference)->y0 ? bounds.y0 : (*clip_reference)->y0;
		clipped.y1 = bounds.y1 > (*clip_reference)->y1 ? (*clip_reference)->y1 : bounds.y1;
		if (!(clipped.x0 > clipped.x1 || clipped.y0 > clipped.y1))
		{
			// The first four numbers of the bounds, x and y, are laid out like a box2f.
			*(box2f *)&result->bounds = clipped;
			if (make_hull)
				result->hull_count = (short)polygon2d_build_xy_hull(projected_count, projected, result->hull);
			result->bounds.z0 = bounds.z0;
			result->bounds.z1 = bounds.z1;
			success = true;
		}
	}
	return success;
}

/* Clips line segments at the near and far planes of a view, projects what is left and writes its bounds.
   Returns true if any segment survives. If none does, the bounds are empty.
   Takes up to 16 endpoint pairs. clip_near enables near clipping. clip_far enables far clipping
   only if the view has a far plane or clips far segments. The projected points and count are
   optional outputs. */
// @retail 0x1652e0
bool view_clip_and_project_segments(s_planar_camera_view *view, real margin, const point3f *points, long point_count,
	point3f *projected_points, short *projected_count, s_bounds3d *bounds, bool clip_near, bool clip_far)
{
	point3f local_points[k_maximum_clip_points];
	byte inside[k_maximum_clip_points];
	byte segment_culled[k_maximum_clip_segments];
	plane3f planes[k_clip_plane_count];
	bool all_culled = true;

	clip_far &= (view->has_far_plane || view->clips_far_segments);
	*bounds = *g_real_math_empty_bounds3d;

	memset(segment_culled, 0, sizeof(segment_culled));

	// Build the near and far clipping planes with normals pointing into the view volume.
	// The near plane is first put through the eye, then moved forward by near_distance.
	real near_sum = view->volume_distance + margin;
	real near_distance = k_projection_minimum_depth > near_sum ? k_projection_minimum_depth : near_sum;

	vector3f const *eye = &view->eye;
	planes[_clip_plane_near].n = view->backward_direction;
	planes[_clip_plane_near].d = eye->i * planes[_clip_plane_near].n.i +
		eye->k * planes[_clip_plane_near].n.k +
		eye->j * planes[_clip_plane_near].n.j;
	plane_flip(&planes[_clip_plane_near], &planes[_clip_plane_near]);
	planes[_clip_plane_near].d += near_distance;

	vector3f negated;
	vector3f_negate(&view->backward_direction, &negated);
	vector3f const *far_corner = &view->far_corner;
	planes[_clip_plane_far].n = negated;
	planes[_clip_plane_far].d = far_corner->i * planes[_clip_plane_far].n.i +
		far_corner->k * planes[_clip_plane_far].n.k +
		far_corner->j * planes[_clip_plane_far].n.j;
	plane_flip(&planes[_clip_plane_far], &planes[_clip_plane_far]);

	// Copy the endpoints and clip each segment against the enabled planes.
	memcpy(local_points, points, point_count * sizeof(point3f));

	for (long pass = 0; pass < k_clip_plane_count; pass++)
	{
		plane3f *plane;
		if (pass == _clip_plane_near)
		{
			if (!clip_near)
				continue;
			plane = &planes[_clip_plane_near];
		}
		else
		{
			if (pass == _clip_plane_far && !clip_far)
				continue;
			plane = &planes[_clip_plane_far];
		}

		// Count endpoints on the plane as inside.
		long i;
		for (i = 0; i < point_count; i++)
		{
			inside[i] = plane->n.i * local_points[i].x + plane->n.k * local_points[i].z +
				plane->n.j * local_points[i].y - plane->d > -k_real_epsilon ? 1 : 0;
		}

		// Discard outside pairs and trim crossings at the plane.
		long segment_count = point_count / 2;
		long segment = 0;
		if (segment_count > 0)
		{
			do
			{
				segment_culled[segment] |= (!inside[segment * 2] && !inside[segment * 2 + 1]);
				if (!segment_culled[segment] && inside[segment * 2] != inside[segment * 2 + 1])
				{
					point3f *p0 = &local_points[segment * 2];
					point3f *p1 = &local_points[segment * 2 + 1];
					vector3f delta;
					vector3d_from_points3d(p0, p1, &delta);
					real fraction = ray_get_plane_parameter(p0, &delta, (s_plane const *)plane);
					point3f intersection;
					vector3f_add_scaled((vector3f const *)p0, &delta, fraction, (vector3f *)&intersection);
					if (!inside[segment * 2])
						*p0 = intersection;
					else
						*p1 = intersection;
				}
				segment++;
			} while (segment < segment_count);
		}
	}

	// Project x and y at unit depth. Clamp z only for the division, keeping the camera-space z
	// in both the projected points and the bounds.
	long total = 0;
	long segment = 0;
	long segment_count = point_count / 2;
	if (segment_count > 0)
	{
		do
		{
			if (!segment_culled[segment])
			{
				all_culled = false;
				// As in the original, out advances even when projected_points is NULL.
				point3f *out = &projected_points[total];
				for (long endpoint = 0; endpoint < 2; endpoint++)
				{
					point3f camera_point;
					transform_point(&view->inverse, &local_points[segment * 2 + endpoint], &camera_point);
					real clamped_z = camera_point.z > -k_projection_minimum_depth ? -k_projection_minimum_depth : camera_point.z;
					real inverse_depth = -1.0f / clamped_z;
					point3f projected_point;
					projected_point.x = camera_point.x * inverse_depth;
					projected_point.y = camera_point.y * inverse_depth;
					projected_point.z = camera_point.z;
					if (projected_points)
						*out = projected_point;
					// Even callers that skip the points get their bounds.
					if (bounds->x0 > projected_point.x)
						bounds->x0 = projected_point.x;
					if (projected_point.x > bounds->x1)
						bounds->x1 = projected_point.x;
					if (bounds->y0 > projected_point.y)
						bounds->y0 = projected_point.y;
					if (projected_point.y > bounds->y1)
						bounds->y1 = projected_point.y;
					if (bounds->z0 > projected_point.z)
						bounds->z0 = projected_point.z;
					if (projected_point.z > bounds->z1)
						bounds->z1 = projected_point.z;
					out++;
					total++;
				}
			}
			segment++;
		} while (segment < segment_count);
	}

	if (projected_count)
		*projected_count = (short)total;
	return !all_culled;
}
