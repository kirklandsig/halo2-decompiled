/* The camera that the renderer draws a view with: its placement, its lens, the rectangles of the view on the
   screen and the zoom or shift of the picture. */
#ifndef CAMERA_STORAGE_H
#define CAMERA_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

struct short_rectangle2d { short top, left, bottom, right; };

/* The part of the picture that is drawn, and the safe area inside it that every television shows */
struct s_screen_rectangles
{
	short_rectangle2d display;
	short_rectangle2d safe_area;
};

/* What g_render_display_setup (shader_pass_parameters.h) holds */
struct s_display_setup
{
	byte is_ready;  /* the renderer has been started, so there is a graphics device */
	s_screen_rectangles screen_rectangles;
};

/* The field of view spans outer; the rectangle before it is the part of outer that is drawn. With has_crop
   the picture shows only a part of itself, crop_scale of its size, around a centre given from -1 to 1.
   Without it, has_offset shifts the picture by pixels of a 640 by 480 screen. */
struct s_camera_storage
{
    point3f position;
    vector3f forward;
    vector3f up;
    bool unused24;  /* set to false and never read */
    byte unknown25[3];
    real angle; /* the vertical field of view in radians */
    real scale;
    short top, left, bottom, right;
    short_rectangle2d outer;
    real near_distance, far_distance;
    dword near_clip_plane[4];
    bool has_crop;
    byte unknown59[3];
    real center_x, center_y, crop_scale;
    bool has_offset;
    byte unknown69[3];
    real offset_x, offset_y;
};

#include "render_view_storage.h"
CHECK_OFFSET(s_camera_storage, position, 0x0);
CHECK_OFFSET(s_camera_storage, forward, 0xc);
CHECK_OFFSET(s_camera_storage, forward.k, 0x14);
CHECK_OFFSET(s_camera_storage, up, 0x18);
CHECK_OFFSET(s_camera_storage, unused24, 0x24);
CHECK_OFFSET(s_camera_storage, angle, 0x28);
CHECK_OFFSET(s_camera_storage, scale, 0x2c);
CHECK_OFFSET(s_camera_storage, top, 0x30);
CHECK_OFFSET(s_camera_storage, left, 0x32);
CHECK_OFFSET(s_camera_storage, bottom, 0x34);
CHECK_OFFSET(s_camera_storage, right, 0x36);
CHECK_OFFSET(s_camera_storage, outer, 0x38);
CHECK_OFFSET(s_camera_storage, near_distance, 0x40);
CHECK_OFFSET(s_camera_storage, far_distance, 0x44);
CHECK_OFFSET(s_camera_storage, near_clip_plane, 0x48);
CHECK_OFFSET(s_camera_storage, has_crop, 0x58);
CHECK_OFFSET(s_camera_storage, center_x, 0x5c);
CHECK_OFFSET(s_camera_storage, center_y, 0x60);
CHECK_OFFSET(s_camera_storage, crop_scale, 0x64);
CHECK_OFFSET(s_camera_storage, has_offset, 0x68);
CHECK_OFFSET(s_camera_storage, offset_x, 0x6c);
CHECK_OFFSET(s_camera_storage, offset_y, 0x70);

CHECK_SIZE(s_camera_storage, 0x74);

#endif
