/* The combat group chooses how to fight. In a ranged attack the actor seeks a firing position with a clear
   shot. actor_rate_line_of_fire tests the shot from such a position. */

#ifndef ACTOR_BEHAVIOR_COMBAT_H
#define ACTOR_BEHAVIOR_COMBAT_H

#include "aim_origin_modes.h"

union point3f;
struct s_slot_group_handler;
struct s_slot_action_handler;

extern s_slot_group_handler g_actor_behavior_combat;
extern s_slot_action_handler g_actor_behavior_ranged_attack;

/* The aim_origin_mode of actor_rate_line_of_fire, and of that function alone, for a shot from just above the
   ground. It takes the place of _aim_origin_current. */
enum { _aim_origin_near_ground = 0 };

/* Rates the line of fire from a firing position to the prop's last observed sight point. A prop represents an
   object or swarm known to the actor's group.
   Returns _sight_clear (0), _sight_blocked_near_source (2) for a hit within the first unit of a line at
   least one unit long, otherwise _sight_blocked (4). The names are in ai_visibility_probes.h.
   aim_origin_mode selects where the shot starts: _aim_origin_near_ground, or an e_aim_origin_mode other than
   _aim_origin_current. _aim_origin_near_ground starts 0.05 units above firing_position. For a living biped on foot,
   _aim_origin_standing and _aim_origin_crouching predict its standing and crouching eye height there.
   _aim_origin_weapon_offset is unsafe for a living biped on foot, because it reads the forward vector and
   offsets that this function passes as null. */
short __fastcall actor_rate_line_of_fire(
	long actor_index, long prop_ref_index, point3f const *firing_position, long aim_origin_mode);

#endif
