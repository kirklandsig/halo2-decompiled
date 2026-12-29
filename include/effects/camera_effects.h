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

/* Stops steady rumble for the player at player_index, a player pool handle rather than a local slot.
   Does nothing if the player's local slot (user_index) is NONE. */
void __fastcall rumble_reset_motor_levels(long player_index);

/* Fades from a color over the given number of thirtieths of a second. */
void __fastcall screen_fade_from_color(real red, short duration_in_thirtieths, real green, real blue);

/* Gets the color over a local player's screen and its strength from zero to one. A screen fade hides the player's
   flash even at zero strength. A local_index of NONE checks only the fade. With neither effect, only the amount
   is written, as zero. */
void __fastcall screen_fade_evaluate(long local_index, s_screen_fade_result *result);

/* Starts a screen flash in a local player's slot, converting seconds to ticks and multiplying strength
   by scale. Types 1 through 6 select _screen_flash_alpha through _screen_flash_tint of
   e_screen_flash_blend (frame_storage.h). Ignores type 0 (_screen_flash_off) and any request shorter
   than the time left on a flash of higher priority. */
void __fastcall camera_effects_request_flash(
	s_screen_flash_request *request, s_player_camera_effects *slot, real scale);

/* Shows a hit to a local player with a flash, rumble, a kick and shake of the view, sounds and the indicators
   that tell where it came from. Does nothing for user_index NONE.
   The first response of the damage tag that suits the unit's shields supplies rumble and a sound track. It
   requests a flash only if both duration in seconds and amount exceed 0.05. The kick, the shake and the tag's own
   sound need no such response.
   flash_scale controls the flash, and feedback_scale weights rumble, kick and shake. direction points to a vector3f
   for the kick. With lights_indicators, owner points to an s_damage_owner. An object index of NONE
   suppresses the indicators. A hit can force the lower indicator. Otherwise a valid unit, owner object
   and view let the indicators show the direction to that object. */
void __stdcall camera_effects_on_damage(
	long user_index, long tag_index, void *owner, void *direction, long unused, real flash_scale, real feedback_scale,
	bool lights_indicators);

/* Adds scripted shake to the caller's adjustment in view space, or the player's kick and shake
   if no script is shaking the camera. The caller applies the adjustment to the finished view.
   Leaves the matrix alone for NONE. */
void __stdcall camera_effects_apply_motion(long local_index, transform4x3f *matrix);

#endif
