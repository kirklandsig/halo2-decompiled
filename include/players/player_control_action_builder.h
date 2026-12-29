/* How one local player's controls become an action for the simulation each frame. */

#ifndef PLAYER_CONTROL_ACTION_BUILDER_H
#define PLAYER_CONTROL_ACTION_BUILDER_H

#include "base_definitions.h"

struct s_player_action;

/* Builds one local player's action for this frame. Samples the gamepad, turns the view, updates the
   equipment choices of a controlled unit and writes the action with its targets.
   acting_player_index is a full player index, slot and salt (see data_array.h). The gamepad is sampled
   even when a menu, pending request or camera blocks input. Then only a new confirm press survives in
   the sample, because it can still ask for a revert during a cutscene.
   frame_seconds measures real time. elapsed_seconds follows the game speed. */
void __stdcall player_control_build_action(
	long acting_player_index, real frame_seconds, real elapsed_seconds, s_player_action *action);

#endif
