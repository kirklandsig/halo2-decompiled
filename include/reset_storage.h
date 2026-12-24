#ifndef RESET_STORAGE_H
#define RESET_STORAGE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include <stddef.h>

/* g_render_main_target_index (g_render_main_target_index, still a separate global) probably sits in address-taken storage too, just ahead of this block:
   file-scope pointers to g_render_main_target_index, g_reset_storage.shader and g_reset_storage.unknown_4858c8
   moved texture_stage_set_engine_source the same way for all three. */
struct s_light_color_pair
{
    /* Holds the first color of the light being drawn, scaled by its fade over distance */
    vector3f first;
    /* Holds the second color of the light being drawn; black leaves out the passes that need it */
    vector3f second;
};

struct s_reset_storage
{
    /* the shader pointer at g_reset_storage shares this storage: callers reload it after a call that writes
       another member (light_apply_shader_constants after shader_inputs_set_context, which writes input_masks)
       */
    byte *shader;
    short light_kind;
    byte unknown_4858ca[0x4858cc - 0x4858ca];
    /* Holds the object the light being drawn is attached to by a marker, or -1 */
    long attached_object_index;
    /* Is true when the light being drawn is a game light, whose center and radius are stored beside it */
    bool has_bounding_sphere;
    byte unknown_4858d1[0x485934 - 0x4858d1];
    /* Holds the center of the sphere around the light being drawn */
    point3f bounding_center;
    /* Holds the radius of the sphere around the light being drawn */
    real light_radius;
    s_light_color_pair colors;
    /* Holds the factor both colors of the light being drawn are multiplied by for the shaders */
    real intensity;
    real unknown_485960;
    /* Holds the part of the screen the light being drawn can reach: left, right, top, bottom and depths */
    real light_screen_bounds[6];
    real projection_constants[36];
    /* the light block that light_begin_rendering fills: the previous and current vectors passed to 0x497a0, its
       mode, and the light's scales; address-taken, so every other store and load may alias it */
    real unshifted_projection_rows[8];
    /* Holds how often the light's colors were halved to fit 0 to 1: none, once or twice */
    long color_halvings;
    /* Holds how dark the shadow of the light being drawn is, from its fade over distance */
    real shadow_opacity;
    /* Scales the size of the shadow map with the light's distance, down to 128 pixels */
    real shadow_resolution_scale;
    /* Holds the fade over distance that the light's first color is multiplied by */
    real primary_color_fade;
    /* Holds the fade over distance that the light's second color is multiplied by, never above the first */
    real secondary_color_fade;
    /* Is above zero while the light is near enough for the better shadow pass with a wider border */
    real shadow_filter_fade;
    /* Is true when the light being drawn also draws a shadow map */
    byte casts_shadow;
    byte unknown_485a45[2];
    byte projection_mode;  /* light_shadow_set_constants stores this at 0x4914b */
    byte unknown184[0x485a60 - 0x485a48];
    long bitmap_index;
    long secondary_color_mode;
    long material_switch;
    real primary_light_scale;
    real ambient_light_boost;
    byte unknown_485a74[0x485b48 - 0x485a74];
    union
    {
        byte data[0x1fc0];
        struct
        {
            byte unknown_0[0x30];
            dword input_masks[5];
            byte unknown_44[0x1740 - 0x44];
            dword texture_masks[17][32];
        };
    };
};

extern s_reset_storage g_reset_storage;

typedef char assert_reset_size[(sizeof(s_reset_storage) == 0x1fc0 + 0x284) ? 1 : -1];

typedef char assert_reset_light_block[(offsetof(s_reset_storage, unshifted_projection_rows) == 0x485a0c - 0x4858c4 &&
    offsetof(s_reset_storage, casts_shadow) == 0x485a44 - 0x4858c4 &&
    offsetof(s_reset_storage, attached_object_index) == 0x4858cc - 0x4858c4 &&
    offsetof(s_reset_storage, projection_constants) == 0x48597c - 0x4858c4) ? 1 : -1];
typedef char assert_reset_input_masks[(offsetof(s_reset_storage, input_masks) == 0x284 + 0x30) ? 1 : -1];
typedef char assert_reset_texture_masks[(offsetof(s_reset_storage, texture_masks) == 0x284 + 0x1740) ? 1 : -1];
#endif
