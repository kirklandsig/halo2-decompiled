/* Sends the shots of weapons and the hits of projectiles to the other machines of a distributed network
   game. */

#ifndef SIMULATION_EVENT_SHOTS_H
#define SIMULATION_EVENT_SHOTS_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_collision_test_result;

/* The host or the firing player's client reports a shot. index identifies the weapon and group the barrel. */
void __fastcall simulation_event_send_weapon_fire(
	long index, long group, long target, long node, point3f const *point);

/* The host reports impacts only for projectiles with an entity. A hit on an object with an entity includes
   the hit node and flag, which indicates whether the projectile stopped. Other hits use the world
   impact event. */
void __fastcall simulation_event_send_projectile_impact(
	long index, vector3f const *direction, s_collision_test_result const *collision, bool flag,
	real first_scale, real second_scale);

#endif
