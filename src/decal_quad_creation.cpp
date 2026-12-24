#include "base_definitions.h"
#include "globals.h"
#include "physical_memory.h"
#include "normalize3d.h"
#include <string.h>
// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_cluster_query
{
    byte unknown00[8];
    point3f point;
    byte unknown14[0xc];
    short cluster_index;
};
struct s_decal_projected_vertex
{
    point3f position;
    real texture_u;
    real texture_v;
};
struct s_decal_projected_polygons
{
    s_decal_projected_vertex vertices[1024];
    short vertex_count;
    short polygon_sizes[1024];
    short face_count;
};
struct s_decal_quad_vertex
{
    point3f position;
    dword uv_and_luminance;
};
struct s_decal_chain_fractions
{
    bool reuse;
    byte field_1[7];
    real color_fraction;
    real lifetime_fraction;
    real fade_time_fraction;
};
struct s_decal_projection_settings
{
    byte field_0[0x8c];
    real_bounds orientation_bounds[3];
    byte field_a4[0xec - 0xa4];
    real texture_u_min;
    real texture_u_max;
    real texture_v_min;
    real texture_v_max;
    byte field_fc[4];
    byte bitmap_index;
};
struct s_decal_block_request
{
    long bytes;
    long type;
};
union s_decal_vertex_attributes
{
    color3f color;
    vector3f uv_and_luminance;
};
real vector3f_normalize_get_length(vector3f *arg_0);
void *decal_vertex_cache_get_vertices(long arg_0);
bool __stdcall lightmap_get_collision_color(s_cluster_query const *arg_0, color3f *arg_1);
color3f *color_interpolate(color3f *arg_4, color3f const *arg_0, color3f const *arg_1, dword arg_2, real arg_3);
dword __cdecl pack_color3f(color3f const *arg_0);
long decal_create(long definition_index, long first_index, short cluster_index, short decal_type, bool permanent);
void __stdcall decal_spread_to_clusters(s_cluster_query const *arg_0, real arg_1, long arg_2);
dword vector3d_pack(vector3f const *arg_0);

#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

__forceinline real decal_random_fraction(void)
{
    g_random_seeds->seed = g_random_seeds->seed * 0x19660d + 0x3c6ef35f;
    return (real)(g_random_seeds->seed >> 16) * 1.5259021893143654e-05f;
}
__forceinline void decal_transform_point(transform4x3f const *arg_0, point3f *arg_1)
{
    real local_0 = arg_1->x;
    real local_1 = arg_1->y;
    real local_2 = arg_1->z;
    real local_4;
    if (arg_0->scale != 1.0f)
    {
        local_0 *= arg_0->scale;
        local_1 *= arg_0->scale;
        local_2 *= arg_0->scale;
    }
    local_4 = arg_0->up.i * local_2;
    local_4 += local_1 * arg_0->left.i;
    local_4 += (arg_0->forward.i * local_0);
    arg_1->x = (local_4 + arg_0->position.x);
    local_4 = arg_0->forward.j * local_0;
    local_4 += arg_0->up.j * local_2;
    local_4 += (arg_0->left.j * local_1);
    arg_1->y = (local_4 + arg_0->position.y);
    local_4 = (arg_0->forward.k * local_0);
    local_4 += arg_0->up.k * local_2;
    local_4 += arg_0->left.k * local_1;
    arg_1->z = local_4 + arg_0->position.z;
}

#pragma inline_depth(1)
// Retail widens the quad count into EAX and loads the allocator into EDX at
// 0x180f0d. The block request keeps both inputs together without a stack spill.
// @retail 0x180d80
long __stdcall decal_create_from_polygons(s_decal_projection_settings const *arg_0, transform4x3f const *arg_1, long arg_2, s_cluster_query const *arg_3, bool arg_4, s_decal_projected_polygons const *arg_5, s_decal_chain_fractions *arg_6)
{
    s_decal_quad_vertex local_0[1024];
    if (arg_5->face_count <= 0 || arg_5->vertex_count <= 0 || arg_3->cluster_index == NONE) return NONE;
    {
        byte const *local_2 = g_tag_instances[arg_2 & 0xffff].bytes;
        vector3f local_3 = {0.0f, 0.0f, 0.0f};
        long quad_total = 0;
        if (arg_0->orientation_bounds[0].hi - arg_0->orientation_bounds[0].lo <= 0.5f &&
            arg_0->orientation_bounds[1].hi - arg_0->orientation_bounds[1].lo <= 0.5f &&
            arg_0->orientation_bounds[2].hi - arg_0->orientation_bounds[2].lo <= 0.5f)
        {
            for (long axis = 0; axis < 3; ++axis)
                local_3.n[axis] = arg_0->orientation_bounds[axis].hi + arg_0->orientation_bounds[axis].lo;
            vector3f_normalize_get_length(&local_3);
            vector3f_scale(&local_3, 0.00390625f, &local_3);
        }
        for (short strip_index = 0; strip_index < arg_5->face_count; strip_index++)
            quad_total += (arg_5->polygon_sizes[strip_index] - 1) / 2;
        s_decal_block_request const request = {(short)quad_total * sizeof(s_decal_quad_vertex[4]), 1};
        long block_index = physical_memory_allocator_reserve((s_physical_object *)g_decal_vertex_cache, request.bytes, request.type);
        if (block_index != NONE)
        {
            long local_6 = decal_create(block_index, NONE, arg_3->cluster_index, *(short *)(local_2 + 4), arg_4);
            if (local_6 != NONE)
            {
                byte *local_7 = g_decals->data + (local_6 & 0xffff) * 0x40;
                s_decal_quad_vertex *local_8 = (s_decal_quad_vertex *)decal_vertex_cache_get_vertices(block_index);
                if (local_8)
                {
                    real local_9 = 0.0f;
                    real local_10 = 1.0f;
                    s_decal_vertex_attributes local_11;
                    if ((*(short *)(local_2 + 4) == 0 || *(short *)(local_2 + 4) == 1) && lightmap_get_collision_color(arg_3, &local_11.color))
                        local_10 = local_11.color.red * 0.29899999499320984f + local_11.color.blue * 0.11400000005960464f + local_11.color.green * 0.5870000123977661f;
                    short point_index = 0;
                    if (point_index < arg_5->vertex_count)
                    {
                        local_11.uv_and_luminance.k = local_10;
                        for (; point_index < arg_5->vertex_count; point_index++)
                        {
                            s_decal_projected_vertex const *local_13 = &arg_5->vertices[point_index];
                            local_11.uv_and_luminance.i = PIN((arg_0->texture_u_max - arg_0->texture_u_min) * local_13->texture_u + arg_0->texture_u_min, 0.0f, 1.0f);
                            local_11.uv_and_luminance.j = PIN((arg_0->texture_v_max - arg_0->texture_v_min) * local_13->texture_v + arg_0->texture_v_min, 0.0f, 1.0f);
                            local_0[point_index].uv_and_luminance = vector3d_pack(&local_11.uv_and_luminance);
                            local_0[point_index].position.x = local_13->position.x + local_3.i;
                            local_0[point_index].position.y = local_13->position.y + local_3.j;
                            local_0[point_index].position.z = local_13->position.z + local_3.k;
                            real local_17 = local_0[point_index].position.x - arg_3->point.x;
                            real local_15 = local_0[point_index].position.y - arg_3->point.y;
                            real local_16 = local_0[point_index].position.z - arg_3->point.z;
                            real local_18 = local_16 * local_16 + local_15 * local_15 + local_17 * local_17;
                            if (point_index == 0) local_9 = local_18;
                            else if (local_18 > local_9) local_9 = local_18;
                        }
                    }
                    *(point3f *)(local_7 + 0xc) = arg_3->point;
                    *(long *)(local_7 + 0x18) = g_game_time_globals->game_time;
                    local_7[0x29] = arg_0->bitmap_index;
                    if (!arg_6->reuse)
                    {
                        arg_6->lifetime_fraction = decal_random_fraction();
                        arg_6->fade_time_fraction = decal_random_fraction();
                    }
                    *(real *)(local_7 + 0x1c) = (*(real *)(local_2 + 0x38) - *(real *)(local_2 + 0x34)) * arg_6->lifetime_fraction + *(real *)(local_2 + 0x34);
                    *(real *)(local_7 + 0x20) = (*(real *)(local_2 + 0x40) - *(real *)(local_2 + 0x3c)) * arg_6->fade_time_fraction + *(real *)(local_2 + 0x3c);
                    *(short *)(local_7 + 0x2a) = (short)quad_total;
                    *(long *)(local_7 + 0x2c) = arg_2;
                    if (!arg_6->reuse) arg_6->color_fraction = decal_random_fraction();
                    color_interpolate(&local_11.color, (color3f *)(local_2 + 0x1c), (color3f *)(local_2 + 0x28), ((dword)local_2[0] >> 1) & 3, arg_6->color_fraction);
                    *(dword *)(local_7 + 0x24) = pack_color3f(&local_11.color);
                    local_7[0x27] = 0xff;
                    point_index = 0;
                    for (short local_14 = 0; local_14 < arg_5->face_count; local_14++)
                    {
                        short local_15 = arg_5->polygon_sizes[local_14];
                        for (short local_16 = 1; local_16 + 1 < local_15; local_16 += 2)
                        {
                            local_8[0] = local_0[point_index];
                            local_8[1] = local_0[point_index + local_16];
                            local_8[2] = local_0[point_index + local_16 + 1];
                            local_8[3] = local_0[local_16 + 2 >= local_15 ? point_index : point_index + local_16 + 2];
                            if (arg_1)
                            {
                                decal_transform_point(arg_1, &local_8[0].position);
                                decal_transform_point(arg_1, &local_8[1].position);
                                decal_transform_point(arg_1, &local_8[2].position);
                                decal_transform_point(arg_1, &local_8[3].position);
                            }
                            local_8 += 4;
                        }
                        point_index += local_15;
                    }
                    arg_6->reuse = (local_2[0] & 1) != 0;
                    long local_1 = *(long *)(local_2 + 0xc);
                    decal_spread_to_clusters(arg_3, local_9, local_6);
                    return local_1;
                }
            }
            ((s_physical_object *)g_decal_vertex_cache)->block_delete(block_index);
        }
    }
    return NONE;
}
#pragma inline_depth(255)
