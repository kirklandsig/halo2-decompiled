#ifndef FRAME_STORAGE_H
#define FRAME_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"

struct s_exposure_state;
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

typedef char assert_frame_camera_size[(sizeof(s_frame_camera) == 0x74) ? 1 : -1];

/* The saved frame is copied whole. The camera rectangle also has unsigned
   readers, and the projection holds a transform beginning at +0x34. */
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
                };
            };

            /* The 0x120 bytes copied from the view's frame records. */
            long field_14c;
            byte unknown150[0xc];
            byte field_15c;
            byte field_15d;
            byte unknown15e[0xa];
            vector3f field_168;
            real field_174;
            real field_178, field_17c;
            vector3f field_180;
            real field_18c;
            real field_190, field_194;
            vector3f field_198;
            real field_1a4;
            color3f color;
            real alpha;
            long tag_index;
            color3f field_1bc;
            byte unknown1c8[0xc];
            real field_1d4, field_1d8;
            real_bounds bounds;
            byte unknown1e4[8];
            vector3f field_1ec;
            real field_1f8;
            byte unknown1fc[0x5c];
            real field_258;
            byte unknown25c[4];
            byte field_260;
            byte unknown261[3];
            real field_264, field_268;

            byte unknown26c[4];
            long blend_mode;
            real weight;
            color4f tint;
            byte unknown288[8];
            s_exposure_state *state;
            byte unknown294[4];
        };
    };
};

extern s_frame_storage g_frame_storage;
#define g_render_frame_top (g_frame_storage.top)
#define g_render_frame_left (g_frame_storage.left)
#define g_render_frame_bottom (g_frame_storage.bottom)
#define g_render_frame_right (g_frame_storage.right)
#define g_screen_flash_blend_mode (g_frame_storage.blend_mode)
#define g_screen_flash_amount (g_frame_storage.weight)
#define g_screen_flash_alpha (g_frame_storage.tint.alpha)
#define g_screen_flash_red (g_frame_storage.tint.red)
#define g_screen_flash_green (g_frame_storage.tint.green)
#define g_screen_flash_blue (g_frame_storage.tint.blue)

typedef char assert_frame_size[(
    offsetof(s_frame_storage, camera) == 0x18 &&
    offsetof(s_frame_storage, camera.angle) == 0x40 &&
    offsetof(s_frame_storage, top) == 0x48 &&
    offsetof(s_frame_storage, projection) == 0x8c &&
    offsetof(s_frame_storage, transform) == 0xc0 &&
    offsetof(s_frame_storage, rotation) == 0xc4 &&
    offsetof(s_frame_storage, field_14c) == 0x14c &&
    offsetof(s_frame_storage, tag_index) == 0x1b8 &&
    offsetof(s_frame_storage, bounds) == 0x1dc &&
    offsetof(s_frame_storage, tint) == 0x278 &&
    offsetof(s_frame_storage, state) == 0x290 &&
    sizeof(s_frame_storage) == 0x298) ? 1 : -1];

#endif
