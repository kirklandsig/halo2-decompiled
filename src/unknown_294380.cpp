#include "unknown_11c920.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_default_placement.h"
#include "object_tag_definitions.h"
#include "unknown_293070.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>
// @flags /O2 /arch:SSE /Gr

struct s_scenario_flock;
struct s_294050;
struct s_294051;
struct s_295600_state
{
    short duration;
    short elapsed;
    vector3f current;
    vector3f previous;
};
struct s_orientation_request_118f90
{
    long name0;
    long name4;
    bool enabled;
    byte unknown09[2];
    bool force;
    byte unknown0c[0xc];
    vector3f forward;
    vector3f up;
};
void function_118f90(s_orientation_request_118f90 *arg_0);
void function_118fe0(long arg_0, bool arg_1);
void function_b9fc0(long arg_0, vector3f *arg_1, vector3f *arg_2);
point3f *function_b9dd0(long arg_0, point3f *arg_1);
real function_30bf0(vector3f *arg_0);
vector3f *function_11d090(vector3f const *arg_0, vector3f *arg_1);
void function_293d30(s_scenario_flock const *arg_0, point3f *arg_1,
    real *arg_2, vector3f *arg_3, bool arg_4, bool *arg_5);
void function_294050(s_294050 const *arg_0, s_294051 const *arg_1,
    point3f const *arg_2, vector3f *arg_3, real *arg_4, real *arg_5);
void function_295600(s_295600_state *arg_0, bool arg_1, real arg_2,
    real arg_3, real arg_4, vector3f *arg_5);
extern s_record_pool *g_51ecb4;

struct s_294380
{
    short field_0;
    short field_2;
    long field_4;
    byte field_8[0x20];
};
struct s_294381
{
    point3f field_0;
    real field_c;
};
struct s_294382
{
    byte field_0[0x14];
    long field_14;
    s_294381 *field_18;
    byte field_1c[0x18];
    real field_34, field_38, field_3c, field_40, field_44, field_48;
    real field_4c, field_50, field_54, field_58, field_5c, field_60;
    real field_64, field_68, field_6c, field_70, field_74, field_78, field_7c;
    long field_80;
};
struct s_294383
{
    byte field_0[0x354];
    s_294382 *field_354;
};
struct s_294384
{
    long field_0;
    short field_4;
    byte field_6[2];
    long field_8;
    bool field_c;
    bool field_d;
    byte field_e[0xa];
    s_295600_state field_18;
};

inline void flock_add_direction(vector3f const *axis, real scale, vector3f *direction);
PRIVATE __forceinline void function_2949aa(s_294384 *arg_0, vector3f const *arg_1)
{
    vector3f *current = &arg_0->field_18.current;
    vector3f *previous = &arg_0->field_18.previous;

    real projection = function_293d31(current, arg_1);
    if (projection < 0.0f)
        *current = *(vector3f *)g_468788;
    projection = function_293d31(previous, arg_1);
    if (projection < 0.0f)
        *previous = *(vector3f *)g_468788;
}
PRIVATE __forceinline void function_294b56(vector3f *arg_0, vector3f *arg_1,
    real *arg_2, real *arg_3)
{
    if (*arg_2 + *arg_3 > 3.0f) *arg_3 = 3.0f - *arg_2;
    function_30bf0(arg_1);
    flock_add_direction(arg_1, *arg_3, arg_0);
    *arg_2 += *arg_3;
}

__forceinline void object_get_forward(long object_index, vector3f *forward);

// @retail 0x294380
void function_294380(long arg_0, long arg_1)
{
    s_294380 *local_0 = &((s_294380 *)g_51ecb4->data)[arg_0 & 0xffff];
    s_294382 *local_1 = &((s_294383 *)g_4e0350)->field_354[local_0->field_2];
    s_slot_object_view *local_2 = object_get(arg_1);
    s_294384 *local_3 = (s_294384 *)flock_object_get_member((s_flock_object *)local_2);
    if (local_2->parent_index != NONE || !local_3) return;
    point3f local_4;
    real local_5 = 0.0f;
    /* arg_1 reread from its stack slot: keeps arg_0 arriving in eax, as retail */
    function_b9dd0(arg_1, &local_4);
    vector3f local_6 = *g_4687a4;
    bool local_7 = !TEST_FIELD_BIT((((s_biped_movement const *)
        (g_4e3b44[local_2->tag_index & 0xffff].bytes + 0xd4))->flags >> 4) & 1);
    real local_8 = local_1->field_34 * 0.5f;
    point3f local_9 = *g_468788;
    short local_15 = 0;
    vector3f local_13 = *g_4687a4;
    vector3f local_14 = *g_4687a4;
    real local_10 = 3.402823466e38f;
    point3f local_11;
    real local_12 = local_1->field_54;
    real local_16 = 0.0f;
    real local_17 = 0.0f;
    real local_18 = 0.0f;
    vector3f local_19;
    vector3f_scale(&local_2->forward, local_1->field_3c, &local_19);
    local_6.i = 0.0f;
    local_6.j = 0.0f;
    local_6.k = 0.0f;
    if (local_1->field_34 > 0.0f)
    {
        s_flock_member_iterator local_20;
        local_20.next_object_index = local_0->field_4;
        local_20.object_index = NONE;
        s_flock_object *local_21;
        while ((local_21 = function_2937a1(&local_20)) != NULL)
        {
            s_slot_object_view *local_22 = (s_slot_object_view *)local_21;
            if (local_22 != local_2)
            {
                point3f local_24;
                function_b9dd0(local_20.object_index, &local_24);
                vector3f local_25;
                vector3d_from_points3d(&local_4, &local_24, &local_25);
                real local_26 = function_30bf0(&local_25);
                if (function_293d31(&local_25, &local_2->forward) > (real)cos(local_1->field_50))
                {
                    if (local_1->field_34 > local_26 && local_26 > 0.0f)
                    {
                        real local_27 = 1.0f / (local_26 * local_26);
                        real local_28 = local_1->field_40 * local_27;
                        flock_add_direction(&local_22->forward, local_28, &local_13);
                        local_16 += local_28;
                        if (local_1->field_38 * local_1->field_38 > local_26 * local_26)
                        {
                            real local_29 = (local_27 - 1.0f / (local_1->field_38 * local_1->field_38)) * local_1->field_44;
                            flock_add_direction(&local_25, -local_29, &local_14);
                            local_17 += local_29;
                        }
                        vector3f_add((vector3f *)&local_9, (vector3f *)&local_24, (vector3f *)&local_9);
                        local_15++;
                    }
                    else if (local_10 > local_26)
                    {
                        local_10 = local_26;
                        local_11 = local_24;
                    }
                }
            }
        }
    }
    vector3f wander_direction;
    function_295600(&local_3->field_18, local_7, local_1->field_74,
        local_1->field_78, local_1->field_7c, &wander_direction);
    if (local_7)
    {
        real wander_strength = function_30bf0(&wander_direction);
        if (wander_strength > 0.0f)
        {
            if (wander_strength > 3.0f) wander_strength = 3.0f;
            function_30bf0(&wander_direction);
            flock_add_direction(&wander_direction, wander_strength, &local_19);
            local_5 = wander_strength;
        }
    }
    else
    {
        vector3f_add(&wander_direction, &local_19, &local_19);
    }
    bool local_32 = false;
    vector3f avoid_direction;
    real avoid_strength;
    function_293d30((s_scenario_flock *)local_1, &local_4, &avoid_strength, &avoid_direction, local_7, &local_32);
    flock_add_direction(&avoid_direction, avoid_strength, &local_19);
    local_5 += avoid_strength;
    if (local_32) function_b75a0(arg_1, &local_4, NULL, NULL, NULL, false);
    if (avoid_strength > 0.0f) function_2949aa(local_3, &avoid_direction);
    else if (!local_7) local_19.k -= local_2->forward.k * local_1->field_48;
    vector3f path_direction;
    real path_strength = 0.0f;
    function_294050((s_294050 *)local_0, (s_294051 *)local_1,
        &local_4, &path_direction, &path_strength, &local_18);
    if (path_strength > 0.0f)
    {
        flock_add_direction(&path_direction, path_strength, &local_19);
        local_5 += path_strength;
        function_2949aa(local_3, &path_direction);
    }
    if (local_15 > 0)
    {
        if (local_5 < 3.0f)
        {
            function_294b56(&local_19, &local_14, &local_5, &local_17);
            if (local_5 < 3.0f)
            {
                function_294b56(&local_19, &local_13, &local_5, &local_16);
                if (local_5 < 3.0f)
                {
                    real centre_weight = local_1->field_5c * (3.0f - local_5);
                    point3f local_40;
                    vector3f_scale((vector3f *)&local_9, 1.0f / local_15, (vector3f *)&local_40);
                    vector3f centre_offset;
                    vector3d_from_points3d(&local_4, &local_40, &centre_offset);
                    real local_35 = function_30bf0(&centre_offset);
                    if (local_35 > local_1->field_60)
                    {
                        if (local_1->field_64 > local_35)
                            centre_weight *= (local_35 - local_1->field_60) / (local_1->field_64 - local_1->field_60);
                        function_294b56(&local_19, &centre_offset, &local_5, &centre_weight);
                    }
                    if (local_35 > local_1->field_34) local_12 = local_1->field_58;
                    else if (local_35 > local_8)
                        local_12 += (local_1->field_58 - local_12) * (local_35 - local_8) / (local_1->field_34 - local_8);
                }
            }
        }
    }
    else if (3.402823466e38f > local_10)
    {
        vector3f nearest_offset;
        vector3d_from_points3d(&local_4, &local_11, &nearest_offset);
        function_30bf0(&nearest_offset);
        flock_add_direction(&nearest_offset, local_1->field_5c, &local_19);
        local_12 = local_1->field_58;
    }
    else local_12 = local_1->field_54;
    if (local_3->field_4 >= 0 && local_3->field_4 < local_1->field_14)
    {
        s_294381 *local_36 = &local_1->field_18[local_3->field_4];
        vector3f target_offset;
        vector3d_from_points3d(&local_4, &local_36->field_0, &target_offset);
        real local_37 = function_30bf0(&target_offset);
        if (local_37 > 0.0f)
        {
            real local_38 = 1.0f;
            if (local_36->field_c > 0.0f) local_38 = local_36->field_c;
            if (local_38 > local_37) local_3->field_c = true;
            else
            {
                real target_strength = local_1->field_4c;
                if (local_5 < 3.0f) function_294b56(&local_19, &target_offset, &local_5, &target_strength);
            }
        }
    }
    if (!(local_12 > local_18)) local_12 = local_18;
    local_6.i = local_12;
    if (local_7) { local_6.k = 0.0f; local_19.k = 0.0f; }
    if (local_3->field_d ? local_5 >= local_1->field_68 * 0.7f : local_5 >= local_1->field_68)
    {
        if (function_30bf0(&local_19) == 0.0f) function_b9fc0(arg_1, &local_19, NULL);
        local_3->field_d = true;
    }
    else
    {
        local_6 = *g_4687a4;
        object_get_forward(arg_1, &local_19);
        local_3->field_d = false;
    }
    s_orientation_request_118f90 local_39;
    function_118f90(&local_39);
    *(vector3f *)local_39.unknown0c = local_6;
    local_39.forward = local_19;
    function_11d090(&local_19, &local_39.up);
    function_118fe0(arg_1, true);
    *(s_orientation_request_118f90 *)((byte *)object_get(arg_1) + 0x13c) = local_39;
}
