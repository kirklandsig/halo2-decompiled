/* The projection of the view that is being rendered: the transforms between the world and the camera and the
   projection matrix, as view_compute_projection_matrices fills them in. It is a part of
   g_render_view_storage. */

#ifndef PROJECTION_STORAGE_H
#define PROJECTION_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

/* scale, right, up, forward and position make the transform from the world to the camera. The world_ vectors
   are the camera's right, up and backward axes in the world, and the projection_ fields are entries of the
   projection matrix. */
struct s_camera
{
	real scale;
	vector3f right;
	vector3f up;
	vector3f forward;
	point3f position;
	byte unknown34[4];
	vector3f world_right;
	vector3f world_up;
	vector3f world_backward;
	byte unknown5c[0x68 - 0x5c];
	box2f rectangle;  /* what the view shows of the plane at distance 1 */
	real projection_scale_x;
	byte unknown7c[0x10];
	real projection_scale_y;
	byte unknown90[8];
	real projection_offset_x;
	real projection_offset_y;
};

struct s_projection_storage
{
    s_camera camera;
    byte field_a0[0x18];
    point2f scale;
};

#include "render_view_storage.h"
CHECK_OFFSET(s_projection_storage, camera, 0x0);
CHECK_OFFSET(s_projection_storage, camera.right.k, 0xc);
CHECK_OFFSET(s_projection_storage, camera.up.k, 0x18);
CHECK_OFFSET(s_projection_storage, camera.forward.k, 0x24);
CHECK_OFFSET(s_projection_storage, camera.position.z, 0x30);
CHECK_OFFSET(s_projection_storage, camera.world_right, 0x38);
CHECK_OFFSET(s_projection_storage, camera.world_up, 0x44);
CHECK_OFFSET(s_projection_storage, camera.world_backward, 0x50);
CHECK_OFFSET(s_projection_storage, camera.rectangle, 0x68);
CHECK_OFFSET(s_projection_storage, field_a0, 0xa0);
CHECK_OFFSET(s_projection_storage, scale, 0xb8);
CHECK_OFFSET(s_projection_storage, scale.y, 0xbc);

CHECK_SIZE(s_projection_storage, 0xc0);

#endif
