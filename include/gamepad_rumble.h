/* Each local player has a constant rumble level and up to eight timed effects. */

#ifndef GAMEPAD_RUMBLE_H
#define GAMEPAD_RUMBLE_H

#include "base_definitions.h"

extern bool g_main_loop_suspended;

/* Allocates game state storage for all local players and shared rumble levels. */
void rumble_allocate_player_states(void);

/* Clears motor levels and timers and marks every player effect slot empty with a scale of one. */
void rumble_reset_player_effects(void);

/* Clears all rumble effects and stops every gamepad motor when the map ends. */
void rumble_stop_on_map_exit(void);

/* Empties every effect slot, zeros all levels and stops both motors of every gamepad. */
void __fastcall rumble_clear_all(void);

/* Adds a damage response to the local player's rumble unless either index is NONE.
   The definition and effect select the response. Its motor levels are multiplied by scale.
   The longest-running timer wins, including empty slots. Ties go to the first slot. */
void __fastcall rumble_player_play_effect(
	long local_player_index, long definition_index, long effect_index, real scale);

/* Evaluates local rumble effects, advances their timers and silences gamepads that receive no update.
   While the main loop is suspended or the simulation waits to run, timers stand still and every gamepad
   is silent. */
void __fastcall rumble_advance_gamepad_effects(real seconds);

#endif
