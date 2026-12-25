// @flags /O2 /arch:SSE /Gr
/* A clear grenade trajectory gives actor_update_weapon_fire one second to request the throw. */

#include "base_definitions.h"
#include "actor_datum.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "actor_grenade_preparation.h"
#include "character_tag_accessors.h"
#include "actor_targeting.h"
#include "ai_projectile_clearance.h"
#include "vocalization_selection.h"

// The throw starts at the actor's eye position. The collision test covers the first 90 percent of
// The throw starts at the actor's look position. The collision test covers the first 90 percent of
// On success the actor keeps the target, launch direction and speed for the attempt.
// @retail 0x1ffa30
bool __stdcall actor_prepare_grenade_throw(s_path_node_position const *target_point, long actor_index, long prop_index, long target_vehicle, bool tracks_target)
{
    bool result = false;
    s_actor_view *actor = actor_get(actor_index);
    byte *grenade_settings = (byte *)actor_get_current_grenade_settings(actor_index);
    point3f target_position;
    if (target_point->output_index != NONE)
    {
        if (!path_node_point_to_world(target_point->output_index, &target_point->point, &target_position))
            target_position = target_point->point;
    }
    else
        target_position = target_point->point;
    if (grenade_settings)
    {
        point3f origin = actor->head_position;
        vector3f direction;
        real speed;
        real flight_time;
        vector3f velocity;
        real gravity;
        if (actor_solve_grenade_trajectory(*(short *)(grenade_settings + 4), &origin, *(real *)(grenade_settings + 0x14),
            &target_position, NULL, false, &direction, &speed, &flight_time, &velocity, &gravity) &&
            ai_projectile_path_is_clear(actor_index, &origin, &velocity, flight_time, gravity, target_vehicle, actor->vehicle_index != NONE))
        {
            actor->grenade_attempt_ticks = g_game_time_globals->ticks_per_second;
            actor->planned_destination = *target_point;
            actor->grenade_target_prop_index = prop_index;
            actor->grenade_target_vehicle_index = target_vehicle;
            actor->throw_direction = direction;
            actor->throw_speed = speed;
            actor->unknown7c6 = false;
            actor->tracks_target = tracks_target;
            result = true;
        }
    }
    return result;
}
