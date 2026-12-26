/* Screen fades, flashes, camera motion and controller rumble from scripts and damage. */

#ifndef CAMERA_EFFECTS_H
#define CAMERA_EFFECTS_H

#include "base_definitions.h"
#include "screen_flash.h"

/* The color that lies over the screen now. type is an e_screen_flash_blend, and amount is its strength from 0 to 1. */
struct s_screen_fade_result
{
	long type;
	real amount;
	s_screen_flash_color color;
};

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

/* Stops steady rumble for the given player datum. Does nothing if the player's user_index is NONE. */
void __fastcall rumble_reset_motor_levels(long player_index);

/* Fades from a color over the given number of thirtieths of a second. */
void __fastcall screen_fade_from_color(real red, short duration_in_thirtieths, real green, real blue);

/* A screen fade hides a local flash even at zero strength. NONE checks only the fade. The result's amount
   ranges from zero to one. With neither effect, only the amount is written, as zero. */
void __fastcall screen_fade_evaluate(long local_index, s_screen_fade_result *result);

/* Copies a flash of type 1 through 6 into the local player's slot, converting seconds to ticks
   and multiplying strength by scale. Ignores type 0 and any request shorter than the time left
   on a flash of higher priority. */
void __fastcall camera_effects_request_flash(
	s_screen_flash_request *request, s_player_camera_effects *slot, real scale);

/* The first response matching the unit's shields supplies rumble and a sound track. It requests
   a flash only if both duration in seconds and amount exceed 0.05. scale controls the flash.
   feedback_scale weights rumble, kick and shake. The damage tag's own sound needs no matching response.
   direction points to a vector3f for the kick. A directional hit uses the object in the s_damage_owner
   at owner for the indicators. Does nothing for user_index NONE. */
void __stdcall camera_effects_on_damage(
	long user_index, long tag_index, void *owner, void *direction, long unused, real scale, real feedback_scale,
	bool directional);

/* Applies scripted shake to the view matrix, or the player's kick and shake if no script is shaking
   the camera. Leaves the matrix alone for NONE. */
void __stdcall camera_effects_apply_motion(long local_index, transform4x3f *matrix);

#endif
