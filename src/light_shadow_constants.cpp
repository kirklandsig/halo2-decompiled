// @flags /O2 /Gr /arch:SSE
/* the render state constants of a projected source: built without /Op, which
   keeps sqrt and tan inline (src/render_pass_states.cpp is /Op) */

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

void texture_stages_apply(void);
void render_target_set_size(long index, dword width, dword height);
long real_ceiled_to_long(real value);
extern real g_shadow_map_vertex_constants[36];

/* sets the vertex constants of a projected source: the depth row scaled by the
   inverse distance, the target's width and height (a size from the source's
   extent, kept within the size limit, split by the aspect and rounded up to a
   multiple of 64), the border terms, and the near and far planes along the
   source's direction. The source's kind is 1 or 2 here; only kind 1 has an
   offset. */
// @retail 0x48ee0
void light_shadow_set_constants(byte const *matrix, byte const *state, byte const *tag)
{
    real border = 0.0f;
    real aspect = (real)sqrt(*(real const *)(state + 8));
    real distance;
    real offset;
#if GAME_BUILD
    /* the console tests for kind 1 alone, so any other runs case 2. Every light of the game's maps is of kind 1 or 2,
       but the kind is 0 as a level gives way to the next (src/contrail_rendering.cpp has the same), and another compiler
       goes on with no distance then */
    switch (*(short const *)(tag + 0x8e) == 1 ? 1 : 2)
#else
    switch (*(short const *)(tag + 0x8e))
#endif
    {
    case 1:
        offset = *(real const *)(state + 0x28);
        distance = *(real const *)(state + 0x64);
        break;
    case 2:
        offset = 0.0f;
        distance = *(real const *)(state + 0x64);
        break;
    default:
        __assume(0);
    }
    real inverse = distance != 0.0f ? (1.0f / distance) : -3.4028234663852886e38f;
    g_shadow_map_vertex_constants[0] = ((vector3f const *)(matrix + 0x28))->i * inverse;
    g_shadow_map_vertex_constants[1] = ((vector3f const *)(matrix + 0x28))->j * inverse;
    g_shadow_map_vertex_constants[2] = ((vector3f const *)(matrix + 0x28))->k * inverse;
    g_shadow_map_vertex_constants[3] = 0.0f - inverse * offset;
    g_shadow_map_vertex_constants[4] = 0.0f - ((vector3f const *)(matrix + 0x28))->i;
    g_shadow_map_vertex_constants[5] = 0.0f - ((vector3f const *)(matrix + 0x28))->j;
    g_shadow_map_vertex_constants[6] = 0.0f - ((vector3f const *)(matrix + 0x28))->k;
    g_shadow_map_vertex_constants[7] = 0.0f;
    long mode;
    if ((bool)((~(g_render_source_storage.groups[2].flags >> 10)) & 1))
        mode = 2;
    else if (g_reset_storage.shadow_filter_fade > 0.0f && *(short const *)(tag + 0x14) == 0)
        mode = 1;
    else
        mode = 0;
    real extent = *(real const *)(state + 4);
    if (*(real const *)(state + 0xc) > 0.0f)
        extent += (real)tan(*(real const *)(state + 0xc) * 0.5f) * distance * 2.0f;
    long max_width = (bool)((g_render_view_storage.flags >> 4) & 1) && !(bool)((g_render_view_storage.flags >> 5) & 1) ? 128 : 512;
    long max_height = (bool)((g_render_view_storage.flags >> 4) & 1) && !(bool)((g_render_view_storage.flags >> 5) & 1) ? 128 : 512;
    real maximum = (real)max_width;
    real size = ((real)sqrt(extent * extent * *(real const *)(state + 8)) * 0.33333334f + *(real const *)(tag + 0x10) * 0.125f) *
        (maximum - 128.0f) * g_reset_storage.shadow_resolution_scale + 128.0f;
    real clamped = size < 128.0f ? 128.0f : size > maximum ? maximum : size;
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
    g_shadow_map_vertex_constants[32] = 1.0f;
    g_shadow_map_vertex_constants[33] = 1.0f;
    g_shadow_map_vertex_constants[34] = 0.0f;
    g_shadow_map_vertex_constants[35] = 0.0f;
    if (mode > 0)
        border = (0.75f * (real)width) / maximum;
    g_shadow_map_vertex_constants[12] = border + 0.5f;
    g_shadow_map_vertex_constants[13] = 0.5f - border;
    g_shadow_map_vertex_constants[15] = 0.0f;
    vector3f const &direction = *(vector3f const *)(matrix + 0x28);
    point3f const &origin = *(point3f const *)matrix;
    plane3f *plane = (plane3f *)&g_shadow_map_vertex_constants[16];
    vector3f normal;
    point3f point;
    point.x = direction.i * 0.01f + origin.x;
    point.y = direction.j * 0.01f + origin.y;
    point.z = direction.k * 0.01f + origin.z;
    vector3f_negate_ab(&direction, &normal);
    plane3f_from_normal_and_point(plane, &normal, &point);
    plane->i *= 100.0f;
    plane->j *= 100.0f;
    plane->k *= 100.0f;
    plane->d *= -100.0f;
    real scale = *(real const *)(tag + 0x30) > *(real const *)(tag + 0x2c)
        ? 1.0f / (*(real const *)(tag + 0x30) - *(real const *)(tag + 0x2c))
        : 1000.0f;
    plane = (plane3f *)&g_shadow_map_vertex_constants[20];
    real near_distance = *(real const *)(tag + 0x2c);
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
