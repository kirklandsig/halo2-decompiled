/* Screen fades, flashes, camera motion and controller rumble from scripts and damage. */

#ifndef CAMERA_EFFECTS_H
#define CAMERA_EFFECTS_H

#include "base_definitions.h"

struct s_screen_fade_result;
struct s_screen_flash_request;
struct s_player_camera_effects;
struct transform4x3f;

/* Advances fades and damage effects by one tick. Clears effects and rumble for absent players. */
void __fastcall camera_effects_update(void);

/* Clears all effects for a new map. A campaign map starts with the screen all white if the scenario
   has k_scenario_starts_white_flag, or else all black. */
void camera_effects_initialize(void);

/* Cancels the local flash unless local_index is NONE. */
void __fastcall camera_effects_clear_flash(long local_index);

/* Warns a player blocking a teleporter with a white flash, shake and rumble. Each tick, scale is
   the fraction of the three seconds before damage that has passed. Does nothing for NONE. */
void __fastcall camera_effects_warn_of_damage(long local_index, real scale);

/* Stops steady rumble for the given player datum. Does nothing if the player has no local controller. */
void __fastcall rumble_reset_motor_levels(long player_index);

/* Fades from a color over the given number of thirtieths of a second. */
void __fastcall screen_fade_from_color(real red, short duration_in_thirtieths, real green, real blue);

/* A screen fade takes precedence over a local flash. NONE checks only the fade. The result's amount
   ranges from zero to one. With neither effect, only the amount is written, as zero. */
void __fastcall screen_fade_evaluate(long local_index, s_screen_fade_result *result);

/* Converts the flash duration from seconds to ticks and multiplies the strength by scale. Does nothing for
   type 0, or while a flash of higher priority has more time left than the new one lasts. */
void __fastcall camera_effects_request_flash(
	s_screen_flash_request *request, s_player_camera_effects *slot, real scale);

/* For a local user, the first response matching the shields supplies flash, rumble and sound. Scale
   controls the flash. Priority weights rumble, kick and shake. Direction guides the kick, and a
   directional hit uses the owner's object for the indicators. Does nothing for user_index NONE. */
void __stdcall camera_effects_on_damage(
	long user_index, long tag_index, void *owner, void *direction, long unused, real scale, real priority,
	bool directional);

/* Applies scripted shake to the view matrix, or the player's kick and shake if no script is shaking
   the camera. Leaves the matrix alone for NONE. */
void __stdcall camera_effects_apply_motion(long local_index, transform4x3f *matrix);

#endif
