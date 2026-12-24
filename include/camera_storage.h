/* The camera that the renderer draws a view with: its placement, its lens, the rectangles of the view on the
   screen and the zoom or shift of the picture. */
#ifndef CAMERA_STORAGE_H
#define CAMERA_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"

struct short_rectangle2d { short top, left, bottom, right; };

/* The field of view spans outer; the rectangle before it is the part of outer that is drawn. With has_crop
   the picture shows only a part of itself, crop_scale of its size, around a centre given from -1 to 1.
   Without it, has_offset shifts the picture by pixels of a 640 by 480 screen. */
struct s_camera_storage
{
    point3f position;
    vector3f forward;
    vector3f up;
    dword field_24;
    real angle; /* the vertical field of view in radians */
    real scale;
    short top, left, bottom, right;
    short_rectangle2d outer;
    real near_distance, far_distance;
    dword near_clip_plane[4];
    dword has_crop;
    real center_x, center_y, crop_scale;
    real has_offset;
    real offset_x, offset_y;
};

#include "render_view_storage.h"
typedef char assert_camera_offset_0[(offsetof(s_camera_storage, position) == 0x0) ? 1 : -1];
typedef char assert_camera_offset_c[(offsetof(s_camera_storage, forward) == 0xc) ? 1 : -1];
typedef char assert_camera_offset_14[(offsetof(s_camera_storage, forward.k) == 0x14) ? 1 : -1];
typedef char assert_camera_offset_18[(offsetof(s_camera_storage, up) == 0x18) ? 1 : -1];
typedef char assert_camera_offset_24[(offsetof(s_camera_storage, field_24) == 0x24) ? 1 : -1];
typedef char assert_camera_offset_28[(offsetof(s_camera_storage, angle) == 0x28) ? 1 : -1];
typedef char assert_camera_offset_2c[(offsetof(s_camera_storage, scale) == 0x2c) ? 1 : -1];
typedef char assert_camera_offset_30[(offsetof(s_camera_storage, top) == 0x30) ? 1 : -1];
typedef char assert_camera_offset_32[(offsetof(s_camera_storage, left) == 0x32) ? 1 : -1];
typedef char assert_camera_offset_34[(offsetof(s_camera_storage, bottom) == 0x34) ? 1 : -1];
typedef char assert_camera_offset_36[(offsetof(s_camera_storage, right) == 0x36) ? 1 : -1];
typedef char assert_camera_offset_38[(offsetof(s_camera_storage, outer) == 0x38) ? 1 : -1];
typedef char assert_camera_offset_40[(offsetof(s_camera_storage, near_distance) == 0x40) ? 1 : -1];
typedef char assert_camera_offset_44[(offsetof(s_camera_storage, far_distance) == 0x44) ? 1 : -1];
typedef char assert_camera_offset_48[(offsetof(s_camera_storage, near_clip_plane) == 0x48) ? 1 : -1];
typedef char assert_camera_offset_58[(offsetof(s_camera_storage, has_crop) == 0x58) ? 1 : -1];
typedef char assert_camera_offset_5c[(offsetof(s_camera_storage, center_x) == 0x5c) ? 1 : -1];
typedef char assert_camera_offset_60[(offsetof(s_camera_storage, center_y) == 0x60) ? 1 : -1];
typedef char assert_camera_offset_64[(offsetof(s_camera_storage, crop_scale) == 0x64) ? 1 : -1];
typedef char assert_camera_offset_68[(offsetof(s_camera_storage, has_offset) == 0x68) ? 1 : -1];
typedef char assert_camera_offset_6c[(offsetof(s_camera_storage, offset_x) == 0x6c) ? 1 : -1];
typedef char assert_camera_offset_70[(offsetof(s_camera_storage, offset_y) == 0x70) ? 1 : -1];

typedef char assert_camera_size[(sizeof(s_camera_storage) == 0x74) ? 1 : -1];

#endif
