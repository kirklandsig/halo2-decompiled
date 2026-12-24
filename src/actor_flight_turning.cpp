// @flags /O2 /arch:SSE /Gr
/* How fast a flying actor may turn: the yaw and pitch toward a wanted direction, limited by the character's
   settings for its vehicle, and the choice of a facing for an actor that hovers. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include <math.h>
#include "sound_playback.h"
#include "axis_rotation.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "effects.h"
#include "object_dispatch.h"

real vector3f_angle_between(vector3f const *a, vector3f const *b);
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);

/* The part of those settings that limits turns; the angles are in degrees. */
struct s_actor_flight_turn_limits
{
    byte field_0[0x30];
    real max_turn_angle;
    real max_turn_change;
    real yaw_scale;
};

// Makes a direction level and of length 1. Gives its level length, or 0 for one too short to use.
PRIVATE __forceinline real actor_flight_normalize_heading(vector3f *heading, real *length = NULL)
{
    heading->k = 0.0f;
    real heading_length = (real)sqrt(heading->i * heading->i + heading->j * heading->j);
    if (!(0.0001f > fabs(heading_length)))
    {
        heading->i = (1.0f / heading_length) * heading->i;
        real inverse_length = 1.0f / heading_length;
        heading->j *= inverse_length;
        heading->k *= inverse_length;
        if (length) *length = heading_length;
        return heading_length;
    }
    if (length) *length = 0.0f;
    return 0.0f;
}

// Turns the current facing toward the desired direction. The yaw and the pitch of one step stay within
// max_turn_angle (90 degrees when the settings give none). Their change since the last step stays within
// max_turn_change, times turn_scale while the turn grows. When either direction is vertical, the result is
// the actor's own facing. The actor's bytes 0x658 and 0x660 hold the last yaw and pitch, 0x65c and 0x664
// the new ones.
// @retail 0x29b2e0
void actor_flight_turn_toward(long actor_index, long object_index, vector3f const *current_facing,
    vector3f const *desired_direction, real turn_scale, vector3f *facing_out)
{
    s_actor_view *actor = DATUM(g_actors, s_actor_view, actor_index);
    s_slot_object_view *object = (s_slot_object_view *)OBJECT_DATUM_GET(object_index);
    s_actor_flight_turn_limits const *limits = (s_actor_flight_turn_limits const *)actor_get_character_vehicle_entry(actor_index, *(long *)object);
    vector3f facing = *desired_direction;
    facing.k = 0.0f;
    real desired_length = normalize3d(&facing);
    vector2f planar_facing = { current_facing->i, current_facing->j };
    vector3f level_facing = *current_facing;
    level_facing.k = 0.0f;
    if (normalize3d(&level_facing) == 0.0f) level_facing = *current_facing;
    real yaw;
    real pitch;
    if (desired_length > 0.0f && normalize2d_fast(&planar_facing) != 0.0f)
    {
        yaw = vector2f_signed_angle_between(&planar_facing, (vector2f const *)&facing);
        if (limits->yaw_scale > 0.0f) yaw *= limits->yaw_scale;
        real desired_pitch = vector3f_angle_between(&facing, desired_direction);
        if (desired_direction->k < 0.0f) desired_pitch = -desired_pitch;
        real current_pitch = vector3f_angle_between(current_facing, &level_facing);
        if (current_facing->k < 0.0f) current_pitch = -current_pitch;
        pitch = desired_pitch - current_pitch;
        real maximum_angle = limits->max_turn_angle > 0.0f ? limits->max_turn_angle * 0.01745329238474369f : 1.5707963705062866f;
        yaw = CLAMP_TO_RANGE(yaw, -maximum_angle, maximum_angle);
        pitch = CLAMP_TO_RANGE(pitch, -maximum_angle, maximum_angle);
        real yaw_delta = yaw - *(real *)((byte *)actor + 0x658);
        real yaw_limit = 6.2831854820251465f;
        if (limits->max_turn_change > 0.0f) yaw_limit = limits->max_turn_change * 0.01745329238474369f;
        if (!(0.0f > *(real *)((byte *)actor + 0x658) * yaw_delta))
        {
            yaw_limit *= turn_scale;
            yaw_delta = CLAMP_TO_RANGE(yaw_delta, -yaw_limit, yaw_limit);
        }
        else
            yaw_delta = CLAMP_TO_RANGE(yaw_delta, -yaw_limit, yaw_limit);
        yaw = yaw_delta + *(real *)((byte *)actor + 0x658);
        real pitch_delta = pitch - *(real *)((byte *)actor + 0x660);
        real pitch_limit = 6.2831854820251465f;
        if (limits->max_turn_change > 0.0f) pitch_limit = limits->max_turn_change * 0.01745329238474369f;
        if (!(0.0f > *(real *)((byte *)actor + 0x660) * pitch_delta))
        {
            pitch_limit *= turn_scale;
            pitch_delta = CLAMP_TO_RANGE(pitch_delta, -pitch_limit, pitch_limit);
        }
        else
            pitch_delta = CLAMP_TO_RANGE(pitch_delta, -pitch_limit, pitch_limit);
        pitch = (real)(pitch_delta + *(real *)((byte *)actor + 0x660));
        /* The result is built in the local of the desired direction, to match the original's code. */
        facing = *current_facing;
        real sine = (real)sin(yaw);
        real cosine = (real)cos(yaw);
        vector3f_rotate_about_axis(&facing, g_real_math_up3d, sine, cosine);
        vector3f const *up = (vector3f const *)((byte *)object + 0x7c);
        vector3f right_axis;
        cross3f(&object->forward, up, &right_axis);
        vector3f_rotate_about_axis(&facing, &right_axis, (real)sin(pitch), (real)cos(pitch));
    }
    else
    {
        facing = *(vector3f *)((byte *)actor + 0x290);
        yaw = 0.0f;
        pitch = 0.0f;
    }
    *(real *)((byte *)actor + 0x65c) = yaw;
    *(real *)((byte *)actor + 0x664) = pitch;
    *facing_out = facing;
}

// Turns toward a level heading: the facing the movement goal asks for, else the aim the actor keeps while it
// moves, else fallback_direction, which may be NULL, else its own facing.
// @retail 0x29b990
void actor_flight_choose_facing(long actor_index, long object_index, vector3f const *current_facing,
    vector3f const *fallback_direction, vector3f *facing_out)
{
    s_actor_view *actor = actor_get(actor_index);
    vector3f heading;
    if (*(bool *)((byte *)actor + 0x4d5))
        heading = *(vector3f *)((byte *)actor + 0x4d8);
    else if (*(bool *)((byte *)actor + 0x5d1))
        heading = *(vector3f *)((byte *)actor + 0x5f8);
    else if (fallback_direction)
        heading = *fallback_direction;
    else
        heading = *(vector3f *)((byte *)actor + 0x290);
    if (actor_flight_normalize_heading(&heading) == 0.0f)
        heading = *(vector3f *)((byte *)actor + 0x290);
    actor_flight_turn_toward(actor_index, object_index, current_facing, &heading, 1.0f, facing_out);
}
