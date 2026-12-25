/* The effects that change what a player sees: the fade of the whole screen to or from a color, the flash
   of color, the kick and the shake of the camera with damage, and the shake that scripts start, with
   their rumble. */

#ifndef CAMERA_EFFECTS_H
#define CAMERA_EFFECTS_H

#include "base_definitions.h"

struct s_screen_fade_result;
struct s_screen_flash_request;
struct s_player_camera_effects;
struct transform4x3f;

/* Runs the effects for one tick. */
void __fastcall camera_effects_update(void);

/* Clears all effects for a new map. A campaign map starts with the screen all white if flag 0x80 of the
   scenario is set, or else all black. */
void camera_effects_initialize(void);

void __fastcall camera_effects_clear_flash(long index);

/* Warns a player who blocks a teleporter, before the damage that follows after three seconds: a white
   flash, a shake and rumble that grow with scale, the part of that time that has passed. It is called
   each tick. */
void __fastcall camera_effects_warn_of_damage(long index, real scale);

/* Stops the steady rumble of a player, which camera_effects_warn_of_damage starts. */
void __fastcall rumble_reset_motor_levels(long player_index);

/* Fades from a color back to the game. x, y and z are red, green and blue, and seconds is in thirtieths of
   a second. */
void __fastcall screen_fade_from_color(real x, short seconds, real y, real z);

/* Gets the color over the screen of a local player and its strength. The fade of the whole screen goes
   before the flash of the player. */
void __fastcall screen_fade_evaluate(long index, s_screen_fade_result *result);

/* Starts a screen flash for a local player, with its strength multiplied by scale. It does nothing for
   type 0, or while a flash of higher priority has more time left than the new one lasts. */
void __fastcall camera_effects_request_flash(s_screen_flash_request *request, s_player_camera_effects *slot, real scale);

/* The first response matching the shields supplies rumble and sound. */
void __stdcall camera_effects_on_damage(
	long user_index, long tag_index, void *owner, void *direction, long unused, real scale, real priority,
	bool directional);

/* Moves the camera of a local player by its effects. */
void __stdcall camera_effects_apply_motion(long local_index, transform4x3f *matrix);

#endif
