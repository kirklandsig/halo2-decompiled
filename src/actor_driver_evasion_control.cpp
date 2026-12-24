// @flags /O2 /arch:SSE /Gr
/* Steers a driver out of the way of a hazard, as the control update of the driver's evasion (0x58, handler in
   actor_behavior_evasion.cpp). */

#include "base_definitions.h"
#include "ai_actor.h"
#include "path_sector_traces.h"

real vector3f_normalize_get_length(vector3f *v);
bool actor_can_evade_along_direction(long actor_index, point2f const *direction, real distance,
    real vertical_distance, bool *vertical_out, s_path_trace_result *trace);

#pragma inline_depth(0)
/* Drives and aims away from the hazard. A hazard faster than 1.5 is evaded across its path, to the side where
   the actor will be in half a second, or to the other side if a trace finds that way blocked; from a slower
   one the actor drives straight away. It boosts when it already faces that way (a cosine above 0.8) and fires
   if its target's threat level is 6 or more. Inlining is off, and the squares are summed in two steps around
   the store of has_direct_movement, to match the original's code. */
// @retail 0x1a9760
void __stdcall actor_behavior_driver_evasion_control(long actor_index, s_slot *slot)
{
    s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
    if (actor->prop_index != NONE)
    {
        short *target_threat_level = (short *)prop_view_get_by_index(actor->prop_index);
        if (target_threat_level && *target_threat_level >= 6)
            actor->wants_to_fire = true;
    }
    vector3f direction = actor->hazard_velocity;
    vector3f hazard_offset;
    vector3f unit;
    vector3f const *facing = &actor->forward;
    double squares = direction.i * direction.i + direction.k * direction.k;
    double &sum = squares;
    actor->has_direct_movement = true;
    for (long component = 0; component < 3; ++component)
        hazard_offset.n[component] = (actor->position.n[component] + actor->velocity.n[component] * 0.5f) - actor->hazard_position.n[component];
    sum += direction.j * direction.j;
    real hazard_speed = (real)sqrt(sum);
    if (!((real)fabs((double)hazard_speed) < 0.0001f))
    {
        real inverse_speed = 1.0f / hazard_speed;
        unit.i = inverse_speed * direction.i;
        unit.j = inverse_speed * direction.j;
        unit.k = direction.k * inverse_speed;
    }
    else
        hazard_speed = 0.0f;
    if (hazard_speed > 1.5f)
    {
        vector3f perpendicular;
        perpendicular.i = 0.0f - unit.j;
        perpendicular.j = unit.i;
        perpendicular.k = unit.k;
        real side_offset = (hazard_offset.j * perpendicular.j + hazard_offset.k * perpendicular.k) + hazard_offset.i * perpendicular.i;
        if (side_offset > 0.0f)
            direction = perpendicular;
        else
        {
            direction.i = perpendicular.i * -1.0f;
            direction.j = perpendicular.j * -1.0f;
        }
        vector3f delta;
        delta.i = actor->position.x - actor->hazard_position.x;
        delta.j = actor->position.y - actor->hazard_position.y;
        delta.k = actor->position.z - actor->hazard_position.z;
        real evade_distance = (delta.k * perpendicular.k + delta.j * perpendicular.j) + delta.i * perpendicular.i;
        if (evade_distance * side_offset < 0.0f)
            evade_distance *= -1.0f;
        direction.k = 0.0f;
        if (vector3f_normalize_get_length(&direction) == 0.0f)
            direction = *g_real_math_forward3d;
        evade_distance += actor->hazard_radius;
        if (evade_distance > 0.0f)
        {
            if (!(evade_distance > 1.5f))
                evade_distance = 1.5f;
        }
        else if (evade_distance > -1.5f)
            evade_distance = -1.5f;
        s_path_trace_result trace;
        if (!actor_can_evade_along_direction(actor_index, (point2f const *)&direction, evade_distance, 0.0f, NULL, &trace))
        {
            direction.i *= -1.0f;
            direction.j *= -1.0f;
            direction.k *= -1.0f;
        }
    }
    else
    {
        direction = hazard_offset;
        if (vector3f_normalize_get_length(&direction) == 0.0f)
            direction = *g_real_math_forward3d;
    }
    vector3f *scaled_direction = &actor->direct_movement_vector;
    scaled_direction->i = direction.i * 10.0f;
    scaled_direction->j = direction.j * 10.0f;
    scaled_direction->k = direction.k * 10.0f;
    actor->aiming_mode = 4;
    actor->aiming_direction_type = 4;
    actor->aiming_target.vector = direction;
    real alignment = facing->j * direction.j;
    alignment += facing->k * direction.k;
    alignment += facing->i * direction.i;
    if (alignment > 0.8f)
        actor_set_boost(actor_index, true);
}
#pragma inline_depth(255)
