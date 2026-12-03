#include "unknown_11c920.h"
#include "globals.h"
#include "slot_handler.h"
#include "unknown_11cc90.h"
#include <math.h>
#include "unknown_124f90.h"
// @flags /O2 /arch:SSE /Gr
#include "axis_rotation.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "effects.h"
#include "object_dispatch.h"

real function_11ce20(vector3f const *arg_0, vector3f const *arg_1);
void rotate_vector_170d70(vector3f *v, vector3f const *axis, real sine, real cosine); /* inline in src/unknown_170d70.cpp */
real function_11cc90(vector2f const *a, vector2f const *b);

struct s_29b2e0
{
    byte field_0[0x30];
    real field_30;
    real field_34;
    real field_38;
};

PRIVATE __forceinline real function_29b32b(vector3f *arg_0, real *length = NULL)
{
    arg_0->k = 0.0f;
    real local_0 = (real)sqrt(arg_0->i * arg_0->i + arg_0->j * arg_0->j);
    if (!(0.0001f > fabs(local_0)))
    {
        arg_0->i = (1.0f / local_0) * arg_0->i;
        real local_1 = 1.0f / local_0;
        arg_0->j *= local_1;
        arg_0->k *= local_1;
        if (length) *length = local_0;
        return local_0;
    }
    if (length) *length = 0.0f;
    return 0.0f;
}

// MATCH (was 130), M3 lane 12 r221. Each turn delta is named and clamped in both arms of its reversal test:
// retail copies the zero for the lower bound above the branch, which both arms computing the bound gives (one
// clamp after the test leaves the copy below it, 3). The two pools are read through the existing DATUM and
// OBJECT_DATUM_GET macros: the inline getters' parameters shift the inlined rotation's temporaries, and no form
// with them matched (best 134). The second axis is the existing cross3f of the forward and up vectors through
// the up pointer; the first turn's sine and cosine are named. The `(real)` on the pitch sum emits no code but
// sets the first rotation's product order (166 without it).
// @retail 0x29b2e0
void function_29b2e0(long arg_0, long arg_1, vector3f const *arg_2,
    vector3f const *arg_3, real arg_4, vector3f *arg_5)
{
    s_actor_view *local_0 = DATUM(g_4f55f0, s_actor_view, arg_0);
    s_slot_object_view *local_1 = (s_slot_object_view *)OBJECT_DATUM_GET(arg_1);
    s_29b2e0 const *local_2 = (s_29b2e0 const *)function_1e5450(arg_0, *(long *)local_1);
    vector3f local_3 = *arg_3;
    local_3.k = 0.0f;
    real local_4 = normalize3d(&local_3);
    vector2f local_6 = { arg_2->i, arg_2->j };
    vector3f local_5 = *arg_2;
    local_5.k = 0.0f;
    if (normalize3d(&local_5) == 0.0f) local_5 = *arg_2;
    real local_8;
    real local_9;
    if (local_4 > 0.0f && normalize2d_fast(&local_6) != 0.0f)
    {
        local_8 = function_11cc90(&local_6, (vector2f const *)&local_3);
        if (local_2->field_38 > 0.0f) local_8 *= local_2->field_38;
        real local_11 = function_11ce20(&local_3, arg_3);
        if (arg_3->k < 0.0f) local_11 = -local_11;
        real local_12 = function_11ce20(arg_2, &local_5);
        if (arg_2->k < 0.0f) local_12 = -local_12;
        local_9 = local_11 - local_12;
        real local_13 = local_2->field_30 > 0.0f ? local_2->field_30 * 0.01745329238474369f : 1.5707963705062866f;
        local_8 = PIN_126660(local_8, -local_13, local_13);
        local_9 = PIN_126660(local_9, -local_13, local_13);
        real yaw_delta = local_8 - *(real *)((byte *)local_0 + 0x658);
        real yaw_limit = 6.2831854820251465f;
        if (local_2->field_34 > 0.0f) yaw_limit = local_2->field_34 * 0.01745329238474369f;
        if (!(0.0f > *(real *)((byte *)local_0 + 0x658) * yaw_delta))
        {
            yaw_limit *= arg_4;
            yaw_delta = PIN_126660(yaw_delta, -yaw_limit, yaw_limit);
        }
        else
            yaw_delta = PIN_126660(yaw_delta, -yaw_limit, yaw_limit);
        local_8 = yaw_delta + *(real *)((byte *)local_0 + 0x658);
        real pitch_delta = local_9 - *(real *)((byte *)local_0 + 0x660);
        real pitch_limit = 6.2831854820251465f;
        if (local_2->field_34 > 0.0f) pitch_limit = local_2->field_34 * 0.01745329238474369f;
        if (!(0.0f > *(real *)((byte *)local_0 + 0x660) * pitch_delta))
        {
            pitch_limit *= arg_4;
            pitch_delta = PIN_126660(pitch_delta, -pitch_limit, pitch_limit);
        }
        else
            pitch_delta = PIN_126660(pitch_delta, -pitch_limit, pitch_limit);
        local_9 = (real)(pitch_delta + *(real *)((byte *)local_0 + 0x660));
        /* the turned facing is built in the first copy: retail keeps it in that copy's home and has two vector homes */
        local_3 = *arg_2;
        real sine = (real)sin(local_8);
        real cosine = (real)cos(local_8);
        rotate_vector_170d70(&local_3, g_4687b0, sine, cosine);
        vector3f const *up = (vector3f const *)((byte *)local_1 + 0x7c);
        vector3f local_18;
        cross3f(&local_1->forward, up, &local_18);
        rotate_vector_170d70(&local_3, &local_18, (real)sin(local_9), (real)cos(local_9));
    }
    else
    {
        local_3 = *(vector3f *)((byte *)local_0 + 0x290);
        local_8 = 0.0f;
        local_9 = 0.0f;
    }
    *(real *)((byte *)local_0 + 0x65c) = local_8;
    *(real *)((byte *)local_0 + 0x664) = local_9;
    *arg_5 = local_3;
}

// @retail 0x29b990
void function_29b990(long arg_0, long arg_1, vector3f const *arg_2,
    vector3f const *arg_3, vector3f *arg_4)
{
    s_actor_view *local_0 = actor_get(arg_0);
    vector3f local_1;
    if (*(bool *)((byte *)local_0 + 0x4d5))
        local_1 = *(vector3f *)((byte *)local_0 + 0x4d8);
    else if (*(bool *)((byte *)local_0 + 0x5d1))
        local_1 = *(vector3f *)((byte *)local_0 + 0x5f8);
    else if (arg_3)
        local_1 = *arg_3;
    else
        local_1 = *(vector3f *)((byte *)local_0 + 0x290);
    if (function_29b32b(&local_1) == 0.0f)
        local_1 = *(vector3f *)((byte *)local_0 + 0x290);
    function_29b2e0(arg_0, arg_1, arg_2, &local_1, 1.0f, arg_4);
}
