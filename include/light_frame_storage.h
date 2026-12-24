/* Object shadows reuse a frame that matches the one at offset 0x84 in each light record.
   For each shadow map, object_shadow_render sets both points to the object's center, aligns the
   axes with its main light and sets the opacity. The other fields keep their initial values. */

#ifndef LIGHT_FRAME_STORAGE_H
#define LIGHT_FRAME_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* The frame starts with s_light_frame_ab. When both points coincide, light_shape_compute_extents
   uses the forward axis as the direction of the light. */
struct s_light_frame_defaults
{
    real position[3];
    real endpoint[3];
    /* A positive distance makes light_compute_bounding_sphere center the bounding sphere at clip_centre. */
    real clip_distance;
    real clip_centre[3];
    /* Both light_shape_build_projections and light_build_projection_constants use these axes.
       light_shadow_set_constants measures depth along forward and offsets it in projection mode 1. */
    real forward[3];
    real up[3];
    /* light_shape_compute_extents scales the near and far distances by this factor. */
    real radius;
    /* light_submit_lens_flare uses one minus value44 and the factor in value4c for flares and beams.
       Newly placed and attached lights start with value48 and value4c both set to one. */
    real value44;
    real value48;
    real value4c;
    /* light_begin_rendering copies these into g_reset_storage.colors.first, g_reset_storage.colors.second
       and g_reset_storage.intensity for light_build_projection_constants. */
    real first_colour[3];
    real second_colour[3];
    real intensity;
    byte unknown6c[8];
    real alpha;
    /* For lights in the pool, light_begin_rendering reads the shadow resolution scale, color fade,
       secondary color fade limit and shadow filter fade from the last four fields. */
    real scale78;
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
