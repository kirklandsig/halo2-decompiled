/* Each frame, the local player's gamepad input updates the view, weapon, grenade and zoom choices. */

#ifndef PLAYER_CONTROL_ACTION_BUILDER_H
#define PLAYER_CONTROL_ACTION_BUILDER_H

#include "base_definitions.h"

struct s_player_action;

/* Reads the gamepad of a local player, updates its view and equipment choices and fills its action.
   frame_seconds measures real time. elapsed_seconds follows the game speed. */
void __stdcall player_control_build_action(
	long acting_player_index, real frame_seconds, real elapsed_seconds, s_player_action *action);

#endif
