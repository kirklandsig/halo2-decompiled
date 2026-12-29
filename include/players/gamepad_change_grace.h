/* Records when the grace period for ending movies on a gamepad change starts, in milliseconds.
   A reset of this timer stores the current GetTickCount value in it.
   A change can end an eligible movie once two seconds pass since either the latest reset
   of this timer or the first recorded gamepad insertion.
   The PC version keeps the timer with the gamepads' input, which is cleared as one block.
   In the matching build, which is compared with the original's code, it is a variable of its own,
   because player_control_read_gamepad needs it so. */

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
