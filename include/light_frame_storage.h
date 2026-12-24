#ifndef LIGHT_FRAME_STORAGE_H
#define LIGHT_FRAME_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* The light frame at g_light_frame_storage, from which object_shadow_render draws an object's shadow. It
   has the layout of the frame a light keeps at +0x84 (s_light_frame_ab in
   src/dynamic_lights.cpp). object_shadow_render writes the two points, the two axes and the
   alpha on every use; the other fields keep the value the image starts with. */
struct s_light_frame_defaults
{
    real position[3];       /* written by object_shadow_render, read by light_shape_compute_extents, light_shape_build_projections,
   light_shadow_set_constants and light_build_projection_constants */
    real endpoint[3];       /* written by object_shadow_render, read by light_shape_compute_extents */
    real clip_distance;     /* light_compute_bounding_sphere tests a light's against 0 and centres the light on the next point */
    real clip_centre[3];
    real forward[3];        /* written by object_shadow_render, read by light_shape_compute_extents, light_shape_build_projections,
   light_shadow_set_constants and light_build_projection_constants */
    real up[3];             /* the same */
    real radius;            /* light_shape_compute_extents multiplies the near and far distances by it */
    real value44;           /* light_submit_lens_flare passes 1 less a light's to the effects drawn at it */
    real value48;           /* 1 in a new light (light_create_for_attachment, light_create_from_placement) */
    real value4c;           /* 1 in a new light; light_submit_lens_flare passes it on */
    real first_colour[3];   /* light_begin_rendering copies it to 0x485944 */
    real second_colour[3];  /* light_begin_rendering copies it to 0x485950 */
    real intensity;         /* light_begin_rendering copies it to 0x48595c and passes it to 0x497a0 */
    byte unknown6c[8];
    real alpha;             /* written by object_shadow_render */
    real scale78;           /* light_begin_rendering reads this and the next three only for a light in the pool */
    real fade;
    real limit;
    real value84;
};

struct s_light_frame_storage
{
    union
    {
        s_light_frame_defaults defaults;
        byte data[0x88];
    };
};

typedef char assert_light_frame_fields[
    offsetof(s_light_frame_defaults, forward) == 0x28 &&
    offsetof(s_light_frame_defaults, radius) == 0x40 &&
    offsetof(s_light_frame_defaults, first_colour) == 0x50 &&
    offsetof(s_light_frame_defaults, alpha) == 0x74 &&
    sizeof(s_light_frame_defaults) == 0x88 ? 1 : -1];

extern s_light_frame_storage g_light_frame_storage;
typedef char assert_light_frame_offset_0[(offsetof(s_light_frame_storage, data) == 0x0) ? 1 : -1];

typedef char assert_light_frame_size[(sizeof(s_light_frame_storage) == 0x88) ? 1 : -1];

#endif
