/* Drives the rumble motors of the gamepads and declares g_main_loop_suspended. Each local player
   has a constant rumble level and up to eight timed effects, combined with the rumble of the camera
   shake that all players share. */

#ifndef GAMEPAD_RUMBLE_H
#define GAMEPAD_RUMBLE_H

#include "base_definitions.h"

/* While this is set, the main loop skips game ticks, drawing, sound and rumble. Nothing in the source sets it. */
extern bool g_main_loop_suspended;

/* Allocates game state storage for all local players and shared rumble levels. */
void rumble_allocate_player_states(void);

/* Clears motor levels and timers and marks every player effect slot empty with a scale of one. */
void rumble_reset_player_effects(void);

/* Clears all rumble effects and requests zero motor levels when the map ends.
   Calls rumble_clear_all to do both. */
void rumble_stop_on_map_exit(void);

/* Empties every effect slot and sets both motor levels to zero for the next input update. */
void __fastcall rumble_clear_all(void);

/* Starts a timed rumble effect for one local player. definition_index selects the damage tag
   and effect_index selects a response in it. Does nothing if either is NONE.
   The response adds its motor levels multiplied by scale to the player's rumble.
   The new effect takes the slot whose timer has run longest and replaces any effect there.
   The timers of empty slots run too. Ties go to the first slot. */
void __fastcall rumble_player_play_effect(
	long local_player_index, long definition_index, long effect_index, real scale);

/* Samples each local player's rumble effects, advances the timers and sends the sampled levels
   to that player's enabled gamepad. All timers advance by unscaled frame seconds, including those
   of empty slots. Gamepads without an update get zero motor levels. While the main loop is
   suspended or the simulation waits to run, timers stand still and all gamepads get zero levels. */
void __fastcall rumble_advance_gamepad_effects(real seconds);

#endif
