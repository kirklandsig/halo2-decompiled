#ifndef LIGHT_FRAME_STORAGE_H
#define LIGHT_FRAME_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* The light frame at 0x47fd18, from which 0x32350 draws an object's shadow. It
   has the layout of the frame a light keeps at +0x84 (s_light_frame_ab in
   src/dynamic_lights.cpp). 0x32350 writes the two points, the two axes and the
   alpha on every use; the other fields keep the value the image starts with. */
struct s_light_frame_defaults
{
    real position[3];       /* written by 0x32350, read by 0xc1a80, 0xc1d90, 0x48ee0 and 0x497a0 */
    real endpoint[3];       /* written by 0x32350, read by 0xc1a80 */
    real clip_distance;     /* 0xc28b0 tests a light's against 0 and centres the light on the next point */
    real clip_centre[3];
    real forward[3];        /* written by 0x32350, read by 0xc1a80, 0xc1d90, 0x48ee0 and 0x497a0 */
    real up[3];             /* the same */
    real radius;            /* 0xc1a80 multiplies the near and far distances by it */
    real value44;           /* 0xc3340 passes 1 less a light's to the effects drawn at it */
    real value48;           /* 1 in a new light (0xc0230, 0xc0520) */
    real value4c;           /* 1 in a new light; 0xc3340 passes it on */
    real first_colour[3];   /* 0x4a1e0 copies it to 0x485944 */
    real second_colour[3];  /* 0x4a1e0 copies it to 0x485950 */
    real intensity;         /* 0x4a1e0 copies it to 0x48595c and passes it to 0x497a0 */
    byte unknown6c[8];
    real alpha;             /* written by 0x32350 */
    real scale78;           /* 0x4a1e0 reads this and the next three only for a light in the pool */
    real fade;
    real limit;
    real value84;
};

struct s_light_frame_storage
{
    union
    {
        s_light_frame_defaults defaults;
        byte field_0[0x88];
    };
};

typedef char assert_light_frame_fields[
    offsetof(s_light_frame_defaults, forward) == 0x28 &&
    offsetof(s_light_frame_defaults, radius) == 0x40 &&
    offsetof(s_light_frame_defaults, first_colour) == 0x50 &&
    offsetof(s_light_frame_defaults, alpha) == 0x74 &&
    sizeof(s_light_frame_defaults) == 0x88 ? 1 : -1];

extern s_light_frame_storage g_light_frame_storage;
#define g_47fd18 (g_light_frame_storage.field_0)
typedef char assert_light_frame_offset_0[(offsetof(s_light_frame_storage, field_0) == 0x0) ? 1 : -1];

typedef char assert_light_frame_size[(sizeof(s_light_frame_storage) == 0x88) ? 1 : -1];

#endif
