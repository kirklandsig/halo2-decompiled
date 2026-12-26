/* How one local player's controls become an action for the simulation each frame. */

#ifndef PLAYER_CONTROL_ACTION_BUILDER_H
#define PLAYER_CONTROL_ACTION_BUILDER_H

#include "base_definitions.h"

struct s_player_action;

/* acting_player_index is a player handle. Samples the gamepad even when a menu, pending request
   or camera blocks input. Only a new confirm press survives in the sample, for cutscene reverts.
   Updates the view and equipment choices for a controlled unit and writes the action and its targets.
   frame_seconds measures real time. elapsed_seconds follows the game speed. */
void __stdcall player_control_build_action(
	long acting_player_index, real frame_seconds, real elapsed_seconds, s_player_action *action);

#endif
