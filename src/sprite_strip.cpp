// @flags /O2 /arch:SSE /Gr
#include "projection_storage.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "real_math_types.h"
#include "render_view_records.h"
#include "normalize3d.h"
#include <math.h>
#include <string.h>

real vector3f_normalize_get_length(vector3f *arg_0);

struct s_sprite_strip_point
{
    point3f position;
    real half_width;
    real half_height;
    dword color;
};

static __forceinline void world_vector_to_view(vector3f const *v, vector3f *out)
{
    real x = v->i, y = v->j, z = v->k;
    if (g_render_view_storage.projection.camera.scale != 1.f)
    {
        x = g_render_view_storage.projection.camera.scale * x;
        y = g_render_view_storage.projection.camera.scale * y;
        z = g_render_view_storage.projection.camera.scale * z;
    }
    out->i = g_render_view_storage.projection.camera.forward.i * z + g_render_view_storage.projection.camera.up.i * y + g_render_view_storage.projection.camera.right.i * x;
    out->j = g_render_view_storage.projection.camera.forward.j * z + g_render_view_storage.projection.camera.up.j * y + g_render_view_storage.projection.camera.right.j * x;
    out->k = g_render_view_storage.projection.camera.forward.k * z + g_render_view_storage.projection.camera.up.k * y + g_render_view_storage.projection.camera.right.k * x;
}

static __forceinline bool vector_within_depth_cone(vector3f const *v)
{
    real limit = v->k * v->k * 4.f;
    return limit > v->i * v->i && limit > v->j * v->j;
}

// Builds the sprite covering the segment between two strip points, or an empty one when it is out of view.
// @retail 0x501e0
void sprite_strip_get_segment_midpoint(s_sprite_strip_point const *arg_0, bool arg_1, s_sprite_strip_point *arg_2)
{
    vector3f local_0;
    vector3f local_1;
    vector3d_from_points3d(&g_render_view_storage.camera.position, &arg_0[0].position, &local_0);
    vector3d_from_points3d(&g_render_view_storage.camera.position, &arg_0[1].position, &local_1);
    world_vector_to_view(&local_0, &local_0);
    world_vector_to_view(&local_1, &local_1);
    if (local_0.k < 0.f && local_1.k < 0.f &&
        vector_within_depth_cone(&local_0) &&
        vector_within_depth_cone(&local_1))
    {
        real local_4 = 0.f - local_0.k;
        real local_5 = 0.f - local_1.k;
        real scale;
        if (arg_1)
            scale = 1.f / (local_5 + local_4);
        else
        {
            local_4 = 1.f;
            local_5 = 1.f;
            scale = 0.5f;
        }
        arg_2->position.x = (arg_0[1].position.x * local_4 + arg_0[0].position.x * local_5) * scale;
        arg_2->position.y = (arg_0[1].position.y * local_4 + arg_0[0].position.y * local_5) * scale;
        arg_2->position.z = (arg_0[1].position.z * local_4 + arg_0[0].position.z * local_5) * scale;
        arg_2->half_width = (arg_0[1].half_width + arg_0[0].half_width) * 0.5f;
        arg_2->half_height = (arg_0[1].half_height + arg_0[0].half_height) * 0.5f;
        arg_2->color = arg_0[0].color;
        if (arg_1)
        {
            real local_7 = (local_1.i * local_4 - local_0.i * local_5) * 2.f;
            real local_8 = (local_1.j * local_4 - local_0.j * local_5) * 2.f;
            real local_9 = local_8 * local_8 + local_7 * local_7;
            if (local_9 >= 0.f)
                arg_2->half_width = (real)(sqrt(local_9) * arg_2->half_width * scale);
        }
        else
        {
            vector3f local_10;
            vector3d_from_points3d(&arg_0[0].position, &arg_0[1].position, &local_10);
            scale = vector3f_normalize_get_length(&local_10);
            real local_12 = dot3f(&g_render_view_storage.camera.forward, &local_10);
            real local_13 = 1.f - local_12 * local_12;
            arg_2->half_width = (real)(sqrt(local_13 < 0.f ? 0.f : local_13 > 1.f ? 1.f : local_13) * arg_2->half_width * scale);
        }
    }
    else
    {
        memset(arg_2, 0, sizeof(*arg_2));
    }
}
