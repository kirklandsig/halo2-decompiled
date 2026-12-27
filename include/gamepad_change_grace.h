/* When the time began in which a gamepad may be missing without the game stopping. The PC version keeps it with the
   gamepads' input, which is cleared as one block. In the matching build it is a variable of its own, because the
   original's code for player_control_read_gamepad needs it so. */

#ifndef GAMEPAD_CHANGE_GRACE_H
#define GAMEPAD_CHANGE_GRACE_H

#include "base_definitions.h"

#if GAME_BUILD
#include "globals.h"
#define g_input_gamepad_change_grace_start_time \
	(((s_player_gamepad_storage *)g_input_gamepad_globals)->change_grace_start_time)
#else
extern dword g_input_gamepad_change_grace_start_time;
#endif

#endif
