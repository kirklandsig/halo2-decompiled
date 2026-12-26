/* The view that is being rendered (g_frame_storage): its camera, its transforms and projection, its fog, the
   flash over its picture and its exposure. */

#ifndef FRAME_STORAGE_H
#define FRAME_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_exposure_state;

/* Where a view is drawn (s_frame_storage.mode). Only the first is in use: nothing in the program asks for the
   others. */
enum e_view_mode
{
	_view_mode_screen = 0,
	_view_mode_screen_copy = 1,  /* into _render_target_screen_copy, without interface */
	_view_mode_small = 2,  /* 128 by 128 pixels, in one pass and without interface or effects */
	k_small_view_size = 128,
};

/* How a screen flash changes the picture. The names follow from the blend states and the pixel shader that
   screen_flash_draw (src/render_device.cpp) sets for each. */
enum e_screen_flash_blend
{
	_screen_flash_off = 0,
	_screen_flash_alpha = 1,
	_screen_flash_subtract = 2,
	_screen_flash_maximum = 3,  /* the brighter of the picture and the color */
	_screen_flash_minimum = 4,  /* the darker of the two */
	_screen_flash_invert = 5,
	_screen_flash_tint = 6,
};

/* The camera: s_camera_storage with only the fields that the readers of the view need. angle is the vertical
   field of view in radians. */
struct s_frame_camera
{
    point3f position;
    vector3f forward;
    vector3f up;
    byte unknown24[4];
    real angle;
    byte unknown2c[4];
    short top, left, bottom, right;
    byte unknown38[8];
    real near_distance, far_distance;
    byte unknown48[0x74 - 0x48];
};

CHECK_SIZE(s_frame_camera, 0x74);

/* view_stack_activate_frame copies a view into it in one piece, as the s_saved_frame_view that it was saved
   as. The rectangle of the camera is there a second time with unsigned fields, which some readers use.
   projection is an s_projection_storage: it starts with the transform from the world to the camera, and
   transform is the one from the camera to the world. */
struct s_frame_storage
{
    union
    {
        byte data[0x298];
        struct
        {
            short index, mode;
            byte unknown04[3];
            byte scaled;
            byte unknown08[0x10];
            union
            {
                s_frame_camera camera;
                struct
                {
                    byte unknown18[0x30];
                    word top, left, bottom, right;
                };
            };
            union
            {
                real projection[48];
                struct
                {
                    byte unknown8c[0x34];
                    union
                    {
                        transform4x3f transform;
                        struct { byte unknownc0[4]; real rotation[9]; };
                    };
                    /* the edges of the view, at one unit ahead of the camera */
                    real view_left_edge, view_right_edge, view_bottom_edge, view_top_edge;
                };
            };

            /* The fog of the view, 0x120 bytes: the s_fog_state that fog_state_compute_for_view fills
               in. tag_index is the tag of the fog sheets, or NONE. */
            long fog_mode;
            byte unknown150[0xc];
            byte is_sky_visible;
            byte covers_sky;
            byte unknown15e[0xa];
            vector3f first_layer_color;
            real first_layer_amount;
            real first_layer_start, first_layer_end;
            vector3f second_layer_color;
            real second_layer_amount;
            real second_layer_start, second_layer_end;
            vector3f third_layer_color;
            real third_layer_amount;
            color3f color;
            real alpha;
            long tag_index;
            color3f sheet_color;
            byte unknown1c8[0xc];
            real minimum_sheet_amount, maximum_sheet_amount;
            real_bounds bounds;
            byte unknown1e4[8];
            vector3f plane_color;
            real plane_amount;
            byte unknown1fc[0x5c];
            real plane_viewer_depth;
            byte unknown25c[4];
            byte draws_layers_with_plane;
            byte unknown261[3];
            real layers_fraction, first_layer_priority;

            byte unknown26c[4];
            /* The flash has a blend mode (e_screen_flash_blend), strength and color. */
            long flash_blend_mode;
            real flash_amount;
            color4f flash_color;
            byte unknown288[8];
            /* The view can have no exposure state, in which case this pointer is NULL. */
            s_exposure_state *state;
            byte unknown294[4];
        };
    };
};

extern s_frame_storage g_frame_storage;

CHECK_LAYOUT(offsetof(s_frame_storage, camera) == 0x18 &&
    offsetof(s_frame_storage, camera.angle) == 0x40 &&
    offsetof(s_frame_storage, top) == 0x48 &&
    offsetof(s_frame_storage, projection) == 0x8c &&
    offsetof(s_frame_storage, transform) == 0xc0 &&
    offsetof(s_frame_storage, rotation) == 0xc4 &&
    offsetof(s_frame_storage, view_left_edge) == 0xf4 &&
    offsetof(s_frame_storage, fog_mode) == 0x14c &&
    offsetof(s_frame_storage, tag_index) == 0x1b8 &&
    offsetof(s_frame_storage, bounds) == 0x1dc &&
    offsetof(s_frame_storage, flash_color) == 0x278 &&
    offsetof(s_frame_storage, state) == 0x290 &&
    sizeof(s_frame_storage) == 0x298);

#endif
