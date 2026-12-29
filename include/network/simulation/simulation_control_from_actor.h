/* The simulation sends an actor's controls in the same format as a player's. An actor is a character run
   by the AI. */

#ifndef SIMULATION_CONTROL_FROM_ACTOR_H
#define SIMULATION_CONTROL_FROM_ACTOR_H

#include "simulation_control.h"

/* Builds a control packet from an actor's controls and its unit's weapon activity.
   input_data is an s_unit_control_input, which gives the aim direction, horizontal throttle and zoom. Yaw wraps
   to 0 through 2 pi radians. object_index must name the actor's unit, which supplies the trigger states.
   The unit also supplies the weapon slots if its weapon set identifier differs from the actor's.
   Reading the weapons clears their pending dry fire flags, the marks left by a pull on an empty weapon. */
void __fastcall simulation_control_from_actor_state(
	const byte *input_data, s_simulation_control_packet *output, long object_index);

#endif
