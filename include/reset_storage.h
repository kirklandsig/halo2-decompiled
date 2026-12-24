/* The renderer keeps the current light, its projection and the shader input and texture masks
   in one shared block. The field offsets let rendering code access each part directly. */

#ifndef RESET_STORAGE_H
#define RESET_STORAGE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include <stddef.h>

struct s_light_color_pair
{
    /* Holds the first color of the light being drawn, scaled by its fade over distance */
    vector3f first;
    /* Holds the second color of the light being drawn; black leaves out the passes that need it */
    vector3f second;
};

struct s_reset_storage
{
    /* The shader pointer and input masks occupy the same block. After shader_inputs_set_context
       changes the masks, light_apply_shader_constants reloads the pointer. */
    byte *shader;
    /* Holds the shape kind of the light being drawn; 0 is the kind without a projected bitmap or cone */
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
    real light_screen_bounds[6];
    real projection_constants[36];
    /* During light_begin_rendering, light_build_projection_constants saves two projection rows
       before the texture offset is added. The mode counts color halvings, from zero to two. */
    real unshifted_projection_rows[8];
    long color_halvings;
    real shadow_opacity;
    real shadow_resolution_scale;
    real primary_color_fade;
    real secondary_color_fade;
    real shadow_filter_fade;
    /* Is true when the light being drawn also draws a shadow map */
    byte casts_shadow;
    byte unknown_485a45[2];
    byte projection_mode;  /* light_shadow_set_constants sets the projection mode. */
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
