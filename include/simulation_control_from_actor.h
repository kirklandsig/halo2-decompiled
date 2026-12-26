/* The simulation sends an actor's controls in the same format as a player's. */

#ifndef SIMULATION_CONTROL_FROM_ACTOR_H
#define SIMULATION_CONTROL_FROM_ACTOR_H

#include "simulation_control.h"

/* Reads an s_unit_control_input. Yaw wraps to 0 through 2 pi radians and only horizontal throttle
   travels with it. A stale weapon choice falls back to the unit's current slots. */
void __fastcall simulation_control_from_actor_state(
	const byte *input_data, s_simulation_control_packet *output, long object_index);

#endif
