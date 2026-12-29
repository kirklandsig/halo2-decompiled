/* The projection record of a camera view. The renderer uses its transforms to go between
   world and camera coordinates and project the result onto the screen. s_projection_storage is the
   whole record and s_camera is its first part. g_render_view_storage holds the record of the current view. */

#ifndef PROJECTION_STORAGE_H
#define PROJECTION_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

/* The first part of the record: two transforms, the edges of the view and the start of the projection matrix.
   The first transform takes world points into camera space. The second gives the camera axes and
   eye position in world space. The projection matrix starts at projection_scale_x and continues
   past the end of this record. view_compute_projection_matrices uses s_view_projection_matrices
   to write both transforms and the full matrix as three separate fields. */
struct s_camera
{
	real scale;
	/* World x, y and z axes in camera space. The camera looks down negative z. */
	vector3f world_x_axis;
	vector3f world_y_axis;
	vector3f world_z_axis;
	point3f world_origin;  /* World origin in camera space. */

	byte world_scale[4];  /* The camera transform has unit scale. */
	vector3f world_right;
	vector3f world_up;
	vector3f world_backward;
	byte world_position[0x68 - 0x5c];  /* Eye position. */

	box2f rectangle;  /* Left, right, bottom and top edges at a view depth of 1. */
	real projection_scale_x;
	byte projection_entries_1_to_4[0x10];
	real projection_scale_y;
	byte projection_entries_6_to_7[8];
	real projection_offset_x;
	real projection_offset_y;
};

/* The complete projection record of a camera view. It names the individual matrix entries used when
   projecting points. s_view_projection_matrices in view_projection_and_weather.cpp lays out the same
   bytes as two transforms and a whole matrix, and writes them.
   The last six entries complete the 4 by 4 matrix. Dividing scale by view depth gives pixels
   per world unit along each screen axis. */
struct s_projection_storage
{
	s_camera camera;
	byte projection_entries_10_to_15[0x18];
	point2f scale;
};

/* The render view embeds the complete projection above. */
#include "render_view_storage.h"

CHECK_OFFSET(s_projection_storage, camera, 0x0);
CHECK_OFFSET(s_projection_storage, camera.world_x_axis.k, 0xc);
CHECK_OFFSET(s_projection_storage, camera.world_y_axis.k, 0x18);
CHECK_OFFSET(s_projection_storage, camera.world_z_axis.k, 0x24);
CHECK_OFFSET(s_projection_storage, camera.world_origin.z, 0x30);
CHECK_OFFSET(s_projection_storage, camera.world_right, 0x38);
CHECK_OFFSET(s_projection_storage, camera.world_up, 0x44);
CHECK_OFFSET(s_projection_storage, camera.world_backward, 0x50);
CHECK_OFFSET(s_projection_storage, camera.rectangle, 0x68);
CHECK_OFFSET(s_projection_storage, projection_entries_10_to_15, 0xa0);
CHECK_OFFSET(s_projection_storage, scale, 0xb8);
CHECK_OFFSET(s_projection_storage, scale.y, 0xbc);

CHECK_SIZE(s_projection_storage, 0xc0);

#endif
