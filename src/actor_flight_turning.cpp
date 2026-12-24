#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include <math.h>
#include "sound_playback.h"
// @flags /O2 /arch:SSE /Gr
#include "axis_rotation.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "effects.h"
#include "object_dispatch.h"

real vector3f_angle_between(vector3f const *arg_0, vector3f const *arg_1);
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);

struct s_actor_flight_turn_limits
{
    byte field_0[0x30];
    real max_turn_angle;
    real max_turn_change;
    real yaw_scale;
};

PRIVATE __forceinline real actor_flight_normalize_heading(vector3f *arg_0, real *length = NULL)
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

// Rotates the current facing toward a desired direction while limiting yaw, pitch and their changes.
// @retail 0x29b2e0
void actor_flight_turn_toward(long arg_0, long arg_1, vector3f const *arg_2,
    vector3f const *arg_3, real arg_4, vector3f *arg_5)
{
    s_actor_view *local_0 = DATUM(g_actors, s_actor_view, arg_0);
    s_slot_object_view *local_1 = (s_slot_object_view *)OBJECT_DATUM_GET(arg_1);
    s_actor_flight_turn_limits const *local_2 = (s_actor_flight_turn_limits const *)actor_get_character_vehicle_entry(arg_0, *(long *)local_1);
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
        local_8 = vector2f_signed_angle_between(&local_6, (vector2f const *)&local_3);
        if (local_2->yaw_scale > 0.0f) local_8 *= local_2->yaw_scale;
        real local_11 = vector3f_angle_between(&local_3, arg_3);
        if (arg_3->k < 0.0f) local_11 = -local_11;
        real local_12 = vector3f_angle_between(arg_2, &local_5);
        if (arg_2->k < 0.0f) local_12 = -local_12;
        local_9 = local_11 - local_12;
        real local_13 = local_2->max_turn_angle > 0.0f ? local_2->max_turn_angle * 0.01745329238474369f : 1.5707963705062866f;
        local_8 = CLAMP_TO_RANGE(local_8, -local_13, local_13);
        local_9 = CLAMP_TO_RANGE(local_9, -local_13, local_13);
        real yaw_delta = local_8 - *(real *)((byte *)local_0 + 0x658);
        real yaw_limit = 6.2831854820251465f;
        if (local_2->max_turn_change > 0.0f) yaw_limit = local_2->max_turn_change * 0.01745329238474369f;
        if (!(0.0f > *(real *)((byte *)local_0 + 0x658) * yaw_delta))
        {
            yaw_limit *= arg_4;
            yaw_delta = CLAMP_TO_RANGE(yaw_delta, -yaw_limit, yaw_limit);
        }
        else
            yaw_delta = CLAMP_TO_RANGE(yaw_delta, -yaw_limit, yaw_limit);
        local_8 = yaw_delta + *(real *)((byte *)local_0 + 0x658);
        real pitch_delta = local_9 - *(real *)((byte *)local_0 + 0x660);
        real pitch_limit = 6.2831854820251465f;
        if (local_2->max_turn_change > 0.0f) pitch_limit = local_2->max_turn_change * 0.01745329238474369f;
        if (!(0.0f > *(real *)((byte *)local_0 + 0x660) * pitch_delta))
        {
            pitch_limit *= arg_4;
            pitch_delta = CLAMP_TO_RANGE(pitch_delta, -pitch_limit, pitch_limit);
        }
        else
            pitch_delta = CLAMP_TO_RANGE(pitch_delta, -pitch_limit, pitch_limit);
        local_9 = (real)(pitch_delta + *(real *)((byte *)local_0 + 0x660));
        /* the turned facing is built in the first copy: retail keeps it in that copy's home and has two vector homes */
        local_3 = *arg_2;
        real sine = (real)sin(local_8);
        real cosine = (real)cos(local_8);
        vector3f_rotate_about_axis(&local_3, g_real_math_up3d, sine, cosine);
        vector3f const *up = (vector3f const *)((byte *)local_1 + 0x7c);
        vector3f local_18;
        cross3f(&local_1->forward, up, &local_18);
        vector3f_rotate_about_axis(&local_3, &local_18, (real)sin(local_9), (real)cos(local_9));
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

// Turns toward a level heading selected from a facing override, movement aim, fallback or current facing.
// @retail 0x29b990
void actor_flight_choose_facing(long arg_0, long arg_1, vector3f const *arg_2,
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
    if (actor_flight_normalize_heading(&local_1) == 0.0f)
        local_1 = *(vector3f *)((byte *)local_0 + 0x290);
    actor_flight_turn_toward(arg_0, arg_1, arg_2, &local_1, 1.0f, arg_4);
}
