#ifndef RESET_STORAGE_H
#define RESET_STORAGE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include <stddef.h>

/* g_render_main_target_index (0x4858b8, still a separate global) probably sits in address-taken storage too, just ahead of this block:
   file-scope pointers to g_render_main_target_index, g_reset_storage.shader and g_reset_storage.unknown_4858c8 moved 0x19530 the same way for all three. */
struct s_light_color_pair
{
    vector3f first;
    vector3f second;
};

struct s_reset_storage
{
    /* the shader pointer at 0x4858c4 shares this storage: callers reload it after a call that writes
       another member (0x3a550 after 0x1bd50, which writes input_masks) */
    byte *shader;
    short light_kind;
    byte unknown_4858ca[0x4858cc - 0x4858ca];
    long attached_object_index;
    bool has_bounding_sphere;
    byte unknown_4858d1[0x485934 - 0x4858d1];
    point3f unknown_485934;
    real unknown_485940;
    s_light_color_pair directions;
    real intensity;
    real unknown_485960;
    real bounds[6];
    real view[36];
    /* the light block that 0x4a1e0 fills: the previous and current vectors passed to 0x497a0, its mode, and the
       light's scales; address-taken, so every other store and load may alias it */
    real vectors[8];
    long mode;
    real alpha;
    real texture_scale;
    real first_scale;
    real second_scale;
    real shadow_filter_fade;
    byte enabled;
    byte unknown_485a45[2];
    byte projection_mode;  /* 0x48ee0 stores this at 0x4914b */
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
#define g_light_current_tag_block (g_reset_storage.shader)
#define g_light_shape_type (g_reset_storage.light_kind)
#define g_light_attached_object_index (g_reset_storage.attached_object_index)
#define g_light_has_bounding_sphere (g_reset_storage.has_bounding_sphere)
#define g_light_bounding_center (g_reset_storage.unknown_485934)
#define g_light_bounding_radius (g_reset_storage.unknown_485940)
#define g_light_primary_color (g_reset_storage.directions.first)
#define g_light_secondary_color (g_reset_storage.directions.second)
#define g_light_intensity (g_reset_storage.intensity)
#define g_485960 (g_reset_storage.unknown_485960)
#define g_light_screen_bounds (g_reset_storage.bounds)
#define g_light_projection_constants (g_reset_storage.view)
#define g_light_unshifted_projection_rows (g_reset_storage.vectors)
#define g_light_color_halvings (g_reset_storage.mode)
#define g_light_shadow_opacity (g_reset_storage.alpha)
#define g_light_shadow_resolution_scale (g_reset_storage.texture_scale)
#define g_light_primary_color_fade (g_reset_storage.first_scale)
#define g_light_secondary_color_fade (g_reset_storage.second_scale)
#define g_light_shadow_filter_fade (g_reset_storage.shadow_filter_fade)
#define g_light_casts_shadow (g_reset_storage.enabled)

typedef char assert_reset_size[(sizeof(s_reset_storage) == 0x1fc0 + 0x284) ? 1 : -1];

typedef char assert_reset_light_block[(offsetof(s_reset_storage, vectors) == 0x485a0c - 0x4858c4 &&
    offsetof(s_reset_storage, enabled) == 0x485a44 - 0x4858c4 &&
    offsetof(s_reset_storage, attached_object_index) == 0x4858cc - 0x4858c4 &&
    offsetof(s_reset_storage, view) == 0x48597c - 0x4858c4) ? 1 : -1];
typedef char assert_reset_input_masks[(offsetof(s_reset_storage, input_masks) == 0x284 + 0x30) ? 1 : -1];
typedef char assert_reset_texture_masks[(offsetof(s_reset_storage, texture_masks) == 0x284 + 0x1740) ? 1 : -1];
#endif
