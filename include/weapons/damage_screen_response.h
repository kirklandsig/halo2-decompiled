/* Defines the flash request, controller rumble and sound track for a hit.
   The game uses the first response that suits the player's shield state. The request determines
   whether a flash plays and can select a stronger flash. camera_effects_on_damage sets the
   displayed color, strength and timing. */

#ifndef DAMAGE_SCREEN_RESPONSE_H
#define DAMAGE_SCREEN_RESPONSE_H

#include "screen_flash.h"
#include "tag_function_data.h"
#include "layout_checks.h"

enum { k_rumble_motor_count = 2 };

/* Duration is in seconds. The function gives the motor level over that interval. */
struct s_rumble_motor
{
	real duration;
	s_function_data function;
};

struct s_damage_screen_response
{
	short type; /* 0 for a player with shields up, 1 for one without (_damage_response_with_shields and
	               _damage_response_without_shields in camera_effects.cpp), any other value for both */
	short unknown02;
	s_screen_flash_request request;
	s_rumble_motor motors[k_rumble_motor_count]; /* left, then right */
	long sound_effect_label; /* string ID for settings that can change the whole mix and play extra sounds */
	real sound_effect_duration; /* seconds */
	s_function_data sound_effect_scale; /* the strength of the sound effect over that time */
};

CHECK_SIZE(s_damage_screen_response, 0x4c);
CHECK_OFFSET(s_damage_screen_response, motors, 0x24);
CHECK_OFFSET(s_damage_screen_response, sound_effect_label, 0x3c);
CHECK_OFFSET(s_damage_screen_response, sound_effect_scale, 0x44);

#endif
