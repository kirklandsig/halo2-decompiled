/* The projection of the view that is being rendered: the transforms between the world and the camera and the
   projection matrix, as view_compute_projection_matrices fills them in. It is a part of
   g_render_view_storage. */

#ifndef PROJECTION_STORAGE_H
#define PROJECTION_STORAGE_H

#include <stddef.h>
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
	byte unknown5c[0x78 - 0x5c];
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
typedef char assert_projection_offset_0[(offsetof(s_projection_storage, camera) == 0x0) ? 1 : -1];
typedef char assert_projection_offset_c[(offsetof(s_projection_storage, camera.right.k) == 0xc) ? 1 : -1];
typedef char assert_projection_offset_18[(offsetof(s_projection_storage, camera.up.k) == 0x18) ? 1 : -1];
typedef char assert_projection_offset_24[(offsetof(s_projection_storage, camera.forward.k) == 0x24) ? 1 : -1];
typedef char assert_projection_offset_30[(offsetof(s_projection_storage, camera.position.z) == 0x30) ? 1 : -1];
typedef char assert_projection_offset_38[(offsetof(s_projection_storage, camera.world_right) == 0x38) ? 1 : -1];
typedef char assert_projection_offset_44[(offsetof(s_projection_storage, camera.world_up) == 0x44) ? 1 : -1];
typedef char assert_projection_offset_50[(offsetof(s_projection_storage, camera.world_backward) == 0x50) ? 1 : -1];
typedef char assert_projection_offset_a0[(offsetof(s_projection_storage, field_a0) == 0xa0) ? 1 : -1];
typedef char assert_projection_offset_b8[(offsetof(s_projection_storage, scale) == 0xb8) ? 1 : -1];
typedef char assert_projection_offset_bc[(offsetof(s_projection_storage, scale.y) == 0xbc) ? 1 : -1];

typedef char assert_projection_size[(sizeof(s_projection_storage) == 0xc0) ? 1 : -1];

#endif
