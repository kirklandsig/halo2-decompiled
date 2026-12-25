/* The simulation sends an actor's controls in the same format as a player's. */

#ifndef SIMULATION_CONTROL_FROM_ACTOR_H
#define SIMULATION_CONTROL_FROM_ACTOR_H

#include "base_definitions.h"

struct s_weapon_activity_result;

/* The packet stores the target direction as yaw and pitch in radians. Yaw wraps into the range from 0 to 2
   pi. Only the two horizontal components of the actor's throttle go into the packet. */
void __fastcall simulation_control_from_actor_state(
	const byte *input, s_weapon_activity_result *output, long object_index);

#endif
