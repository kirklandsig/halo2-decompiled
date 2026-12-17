#include "unknown_11c920.h"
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
struct s_180d80
{
    point3f field_0;
    real field_c;
    real field_10;
};
struct s_180d81
{
    s_180d80 field_0[1024];
    short field_5000;
    short field_5002[1024];
    short field_5802;
};
struct s_180d82
{
    point3f field_0;
    dword field_c;
};
struct s_180d83
{
    bool field_0;
    byte field_1[7];
    real field_8;
    real field_c;
    real field_10;
};
struct s_180d84
{
    byte field_0[0x8c];
    real_bounds field_8c[3];
    byte field_a4[0xec - 0xa4];
    real field_ec;
    real field_f0;
    real field_f4;
    real field_f8;
    byte field_fc[4];
    byte field_100;
};
struct s_decal_block_request
{
    long bytes;
    long type;
};
union s_180d85
{
    color3f field_0;
    vector3f field_c;
};
real function_30bf0(vector3f *arg_0);
void *function_439d0(long arg_0);
bool __stdcall function_d47d0(s_cluster_query const *arg_0, color3f *arg_1);
color3f *function_131c20(color3f *arg_4, color3f const *arg_0, color3f const *arg_1, dword arg_2, real arg_3);
dword __cdecl pack_color3f(color3f const *arg_0);
long function_17cfa0(long definition_index, long first_index, short cluster_index, short decal_type, bool permanent);
void __stdcall function_180b60(s_cluster_query const *arg_0, real arg_1, long arg_2);
dword vector3d_pack(vector3f const *arg_0);

#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

__forceinline real function_180d82(void)
{
    g_4e7408->seed = g_4e7408->seed * 0x19660d + 0x3c6ef35f;
    return (real)(g_4e7408->seed >> 16) * 1.5259021893143654e-05f;
}
__forceinline void function_180d83(transform4x3f const *arg_0, point3f *arg_1)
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
long __stdcall function_180d80(s_180d84 const *arg_0, transform4x3f const *arg_1, long arg_2, s_cluster_query const *arg_3, bool arg_4, s_180d81 const *arg_5, s_180d83 *arg_6)
{
    s_180d82 local_0[1024];
    if (arg_5->field_5802 <= 0 || arg_5->field_5000 <= 0 || arg_3->cluster_index == NONE) return NONE;
    {
        byte const *local_2 = g_4e3b44[arg_2 & 0xffff].bytes;
        vector3f local_3 = {0.0f, 0.0f, 0.0f};
        long quad_total = 0;
        if (arg_0->field_8c[0].hi - arg_0->field_8c[0].lo <= 0.5f &&
            arg_0->field_8c[1].hi - arg_0->field_8c[1].lo <= 0.5f &&
            arg_0->field_8c[2].hi - arg_0->field_8c[2].lo <= 0.5f)
        {
            for (long axis = 0; axis < 3; ++axis)
                local_3.n[axis] = arg_0->field_8c[axis].hi + arg_0->field_8c[axis].lo;
            function_30bf0(&local_3);
            vector3f_scale(&local_3, 0.00390625f, &local_3);
        }
        for (short strip_index = 0; strip_index < arg_5->field_5802; strip_index++)
            quad_total += (arg_5->field_5002[strip_index] - 1) / 2;
        s_decal_block_request const request = {(short)quad_total * sizeof(s_180d82[4]), 1};
        long block_index = function_13d370((s_physical_object *)g_509448, request.bytes, request.type);
        if (block_index != NONE)
        {
            long local_6 = function_17cfa0(block_index, NONE, arg_3->cluster_index, *(short *)(local_2 + 4), arg_4);
            if (local_6 != NONE)
            {
                byte *local_7 = g_4ea950->data + (local_6 & 0xffff) * 0x40;
                s_180d82 *local_8 = (s_180d82 *)function_439d0(block_index);
                if (local_8)
                {
                    real local_9 = 0.0f;
                    real local_10 = 1.0f;
                    s_180d85 local_11;
                    if ((*(short *)(local_2 + 4) == 0 || *(short *)(local_2 + 4) == 1) && function_d47d0(arg_3, &local_11.field_0))
                        local_10 = local_11.field_0.red * 0.29899999499320984f + local_11.field_0.blue * 0.11400000005960464f + local_11.field_0.green * 0.5870000123977661f;
                    short point_index = 0;
                    if (point_index < arg_5->field_5000)
                    {
                        local_11.field_c.k = local_10;
                        for (; point_index < arg_5->field_5000; point_index++)
                        {
                            s_180d80 const *local_13 = &arg_5->field_0[point_index];
                            local_11.field_c.i = PIN((arg_0->field_f0 - arg_0->field_ec) * local_13->field_c + arg_0->field_ec, 0.0f, 1.0f);
                            local_11.field_c.j = PIN((arg_0->field_f8 - arg_0->field_f4) * local_13->field_10 + arg_0->field_f4, 0.0f, 1.0f);
                            local_0[point_index].field_c = vector3d_pack(&local_11.field_c);
                            local_0[point_index].field_0.x = local_13->field_0.x + local_3.i;
                            local_0[point_index].field_0.y = local_13->field_0.y + local_3.j;
                            local_0[point_index].field_0.z = local_13->field_0.z + local_3.k;
                            real local_17 = local_0[point_index].field_0.x - arg_3->point.x;
                            real local_15 = local_0[point_index].field_0.y - arg_3->point.y;
                            real local_16 = local_0[point_index].field_0.z - arg_3->point.z;
                            real local_18 = local_16 * local_16 + local_15 * local_15 + local_17 * local_17;
                            if (point_index == 0) local_9 = local_18;
                            else if (local_18 > local_9) local_9 = local_18;
                        }
                    }
                    *(point3f *)(local_7 + 0xc) = arg_3->point;
                    *(long *)(local_7 + 0x18) = g_510c54->game_time;
                    local_7[0x29] = arg_0->field_100;
                    if (!arg_6->field_0)
                    {
                        arg_6->field_c = function_180d82();
                        arg_6->field_10 = function_180d82();
                    }
                    *(real *)(local_7 + 0x1c) = (*(real *)(local_2 + 0x38) - *(real *)(local_2 + 0x34)) * arg_6->field_c + *(real *)(local_2 + 0x34);
                    *(real *)(local_7 + 0x20) = (*(real *)(local_2 + 0x40) - *(real *)(local_2 + 0x3c)) * arg_6->field_10 + *(real *)(local_2 + 0x3c);
                    *(short *)(local_7 + 0x2a) = (short)quad_total;
                    *(long *)(local_7 + 0x2c) = arg_2;
                    if (!arg_6->field_0) arg_6->field_8 = function_180d82();
                    function_131c20(&local_11.field_0, (color3f *)(local_2 + 0x1c), (color3f *)(local_2 + 0x28), ((dword)local_2[0] >> 1) & 3, arg_6->field_8);
                    *(dword *)(local_7 + 0x24) = pack_color3f(&local_11.field_0);
                    local_7[0x27] = 0xff;
                    point_index = 0;
                    for (short local_14 = 0; local_14 < arg_5->field_5802; local_14++)
                    {
                        short local_15 = arg_5->field_5002[local_14];
                        for (short local_16 = 1; local_16 + 1 < local_15; local_16 += 2)
                        {
                            local_8[0] = local_0[point_index];
                            local_8[1] = local_0[point_index + local_16];
                            local_8[2] = local_0[point_index + local_16 + 1];
                            local_8[3] = local_0[local_16 + 2 >= local_15 ? point_index : point_index + local_16 + 2];
                            if (arg_1)
                            {
                                function_180d83(arg_1, &local_8[0].field_0);
                                function_180d83(arg_1, &local_8[1].field_0);
                                function_180d83(arg_1, &local_8[2].field_0);
                                function_180d83(arg_1, &local_8[3].field_0);
                            }
                            local_8 += 4;
                        }
                        point_index += local_15;
                    }
                    arg_6->field_0 = (local_2[0] & 1) != 0;
                    long local_1 = *(long *)(local_2 + 0xc);
                    function_180b60(arg_3, local_9, local_6);
                    return local_1;
                }
            }
            ((s_physical_object *)g_509448)->block_delete(block_index);
        }
    }
    return NONE;
}
#pragma inline_depth(255)
