/* Each local player has a constant rumble level and up to eight timed effects. */

#ifndef GAMEPAD_RUMBLE_H
#define GAMEPAD_RUMBLE_H

#include "base_definitions.h"

extern bool g_main_loop_suspended;

/* Allocates game state storage for all local players and shared rumble levels. */
void rumble_allocate_player_states(void);

/* Clears motor levels and timers and marks every player effect slot empty with a scale of one. */
void rumble_reset_player_effects(void);

/* Calls rumble_clear_all when the map ends. */
void rumble_stop_on_map_exit(void);

/* Empties every effect slot and sets both motor levels to zero for the next input update. */
void __fastcall rumble_clear_all(void);

/* definition_index selects the damage tag and effect_index a response in it. Does nothing if either
   is NONE. The local player's rumble includes the response's motor levels multiplied by scale.
   The longest-running timer wins, including empty slots. Ties go to the first slot. */
void __fastcall rumble_player_play_effect(
	long local_player_index, long definition_index, long effect_index, real scale);

/* Samples the effects before advancing all timers, even those of empty slots, by unscaled frame seconds.
   Gamepads without an update get zero motor levels. While the main loop is suspended or the simulation
   waits to run, timers stand still and all gamepads get zero levels. */
void __fastcall rumble_advance_gamepad_effects(real seconds);

#endif
