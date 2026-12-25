// @flags /O2 /Gr /arch:SSE
/* A projected light needs a shadow map sized to its beam. The renderer uses nine rows of
   vertex constants to project geometry into the map and measure depth along the beam. */

#include "base_definitions.h"
#include "reset_storage.h"
#include "globals.h"
#include "render_view_storage.h"
#include "render_source_storage.h"
#include "texture_stage_storage.h"
#include "render_pass_states.h"
#include <xtl.h>
#include <math.h>
#include "vector_products.h"
#include "light_shadow_constants.h"
#include "render_device.h"
#include "render_targets.h"
#include "view_projection_and_weather.h"

/* Depth scales by the inverse of the far distance. Only projection mode 1 includes the origin offset. */
// @retail 0x48ee0
void light_shadow_set_constants(byte const *light_frame, byte const *light_shape, byte const *light_definition)
{
    real border = 0.0f;
    real aspect = (real)sqrt(((s_light_shape_view const *)light_shape)->aspect);
    real distance;
    real offset;
#if GAME_BUILD
    /* Map lights use mode 1 or 2, but mode 0 occurs between levels. The PC version follows the console
       and treats every mode except 1 as mode 2 so the distance is always set. */
    switch (((s_light_projection_definition const *)light_definition)->projection_mode == 1 ? 1 : 2)
#else
    switch (((s_light_projection_definition const *)light_definition)->projection_mode)
#endif
    {
    case 1:
        offset = ((s_light_shape_view const *)light_shape)->origin_offset;
        distance = ((s_light_shape_view const *)light_shape)->cone_render.far_distance;
        break;
    case 2:
        offset = 0.0f;
        distance = ((s_light_shape_view const *)light_shape)->cone_render.far_distance;
        break;
    default:
        __assume(0);
    }
    real inverse = distance != 0.0f ? (1.0f / distance) : -3.4028234663852886e38f;
    g_shadow_map_vertex_constants[0] = ((vector3f const *)(light_frame + 0x28))->i * inverse;
    g_shadow_map_vertex_constants[1] = ((vector3f const *)(light_frame + 0x28))->j * inverse;
    g_shadow_map_vertex_constants[2] = ((vector3f const *)(light_frame + 0x28))->k * inverse;
    g_shadow_map_vertex_constants[3] = 0.0f - inverse * offset;
    g_shadow_map_vertex_constants[4] = 0.0f - ((vector3f const *)(light_frame + 0x28))->i;
    g_shadow_map_vertex_constants[5] = 0.0f - ((vector3f const *)(light_frame + 0x28))->j;
    g_shadow_map_vertex_constants[6] = 0.0f - ((vector3f const *)(light_frame + 0x28))->k;
    g_shadow_map_vertex_constants[7] = 0.0f;
    long mode;
    if ((bool)((~(g_render_source_storage.groups[2].flags >> 10)) & 1))
        mode = 2;
    else if (g_reset_storage.shadow_filter_fade > 0.0f && ((s_light_projection_definition const *)light_definition)->shadow_filter_mode == 0)
        mode = 1;
    else
        mode = 0;
    /* The beam width at the far plane determines the map size. Object shadows use a fixed
       128 by 128 map. Other shadows have a budget of 512 by 512 pixels. */
    real extent = ((s_light_shape_view const *)light_shape)->cone_width;
    if (((s_light_shape_view const *)light_shape)->cone_angle > 0.0f)
        extent += (real)tan(((s_light_shape_view const *)light_shape)->cone_angle * 0.5f) * distance * 2.0f;
    long max_width = (bool)((g_render_view_storage.flags >> 4) & 1) && !(bool)((g_render_view_storage.flags >> 5) & 1) ? 128 : 512;
    long max_height = (bool)((g_render_view_storage.flags >> 4) & 1) && !(bool)((g_render_view_storage.flags >> 5) & 1) ? 128 : 512;
    real maximum = (real)max_width;
    real size = ((real)sqrt(extent * extent * ((s_light_shape_view const *)light_shape)->aspect) * 0.33333334f +
        ((s_light_projection_definition const *)light_definition)->shadow_size_bias * 0.125f) *
        (maximum - 128.0f) * g_reset_storage.shadow_resolution_scale + 128.0f;
    real clamped = size < 128.0f ? 128.0f : size > maximum ? maximum : size;
    /* Each side rounds up to a multiple of 64 pixels after the aspect ratio is applied.
       If the area is too large, the longer side shrinks in the same increments. */
    long width = (real_ceiled_to_long(clamped / aspect) + 63) & ~63;
    long height = (real_ceiled_to_long(clamped * aspect) + 63) & ~63;
    if (width * height > max_width * max_height)
    {
        if (width > height) width = (max_width * max_height / height) & ~63;
        else height = (max_width * max_height / width) & ~63;
    }
    g_reset_storage.projection_mode = (byte)mode;
    g_texture_stage_storage.textures[1][0] = 0;
    g_texture_stage_storage.textures[1][1] = 0;
    g_texture_stage_storage.textures[1][2] = 0;
    g_texture_stage_storage.textures[1][3] = 0;
    texture_stages_apply();
    /* Both paths use the full 24-bit depth range. Object shadows leave the size of target 9 unchanged. */
    if ((bool)((g_render_view_storage.flags >> 4) & 1) && !(bool)((g_render_view_storage.flags >> 5) & 1))
    {
        g_shadow_map_vertex_constants[8] = maximum;
        g_shadow_map_vertex_constants[9] = (real)max_height;
        g_shadow_map_vertex_constants[10] = 16777215.0f;
        g_shadow_map_vertex_constants[11] = 1.0f;
    }
    else
    {
        render_target_set_size(9, width, height);
        g_shadow_map_vertex_constants[8] = (real)width;
        g_shadow_map_vertex_constants[9] = (real)height;
        g_shadow_map_vertex_constants[10] = 16777215.0f;
        g_shadow_map_vertex_constants[11] = 1.0f;
    }
    /* The window starts at full size. shadow_map_fit_window can later change this scale and offset. */
    g_shadow_map_vertex_constants[32] = 1.0f;
    g_shadow_map_vertex_constants[33] = 1.0f;
    g_shadow_map_vertex_constants[34] = 0.0f;
    g_shadow_map_vertex_constants[35] = 0.0f;
    /* Modes 1 and 2 scale the border by the computed width divided by the width budget.
       A wide beam can exceed that width while staying within the pixel budget. */
    if (mode > 0)
        border = (0.75f * (real)width) / maximum;
    g_shadow_map_vertex_constants[12] = border + 0.5f;
    g_shadow_map_vertex_constants[13] = 0.5f - border;
    g_shadow_map_vertex_constants[15] = 0.0f;
    /* The first plane faces back toward the light from 0.01 units in front of it.
       The second maps the definition's near and far distances to 0 and 1. If the far distance
       is no greater than the near distance, the scale defaults to 1000. */
    vector3f const &direction = ((s_light_frame_view const *)light_frame)->forward;
    point3f const &origin = ((s_light_frame_view const *)light_frame)->position;
    plane3f *plane = (plane3f *)&g_shadow_map_vertex_constants[16];
    vector3f normal;
    point3f point;
    point.x = direction.i * 0.01f + origin.x;
    point.y = direction.j * 0.01f + origin.y;
    point.z = direction.k * 0.01f + origin.z;
    vector3f_negate_inline(&direction, &normal);
    plane3f_from_normal_and_point(plane, &normal, &point);
    plane->i *= 100.0f;
    plane->j *= 100.0f;
    plane->k *= 100.0f;
    plane->d *= -100.0f;
    real scale = ((s_light_projection_definition const *)light_definition)->far_distance > ((s_light_projection_definition const *)light_definition)->near_distance
        ? 1.0f / (((s_light_projection_definition const *)light_definition)->far_distance - ((s_light_projection_definition const *)light_definition)->near_distance)
        : 1000.0f;
    plane = (plane3f *)&g_shadow_map_vertex_constants[20];
    real near_distance = ((s_light_projection_definition const *)light_definition)->near_distance;
    point.x = direction.i * near_distance + origin.x;
    point.y = direction.j * near_distance + origin.y;
    point.z = direction.k * near_distance + origin.z;
    plane3f_from_normal_and_point(plane, &direction, &point);
    plane->i *= scale;
    plane->j *= scale;
    plane->k *= scale;
    plane->d = 0.0f - plane->d * scale;
    ((vector4f *)&g_shadow_map_vertex_constants[24])[0] = ((vector4f const *)g_reset_storage.unshifted_projection_rows)[0];
    ((vector4f *)&g_shadow_map_vertex_constants[24])[1] = ((vector4f const *)g_reset_storage.unshifted_projection_rows)[1];
    D3DDevice_SetVertexShaderConstantFast(-56, g_shadow_map_vertex_constants, 9);
}
