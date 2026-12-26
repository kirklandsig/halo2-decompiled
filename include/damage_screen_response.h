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
	short type; /* 0 for a player with shields up, 1 for one without, any other value for both */
	short unknown02;
	s_screen_flash_request request;
	s_rumble_motor motors[k_rumble_motor_count];
	long label; /* Sound effect to play. */
	real duration; /* Seconds of sound. */
	s_function_data scale; /* Sound effect scale over that time. */
};

CHECK_SIZE(s_damage_screen_response, 0x4c);
CHECK_OFFSET(s_damage_screen_response, motors, 0x24);
CHECK_OFFSET(s_damage_screen_response, label, 0x3c);
CHECK_OFFSET(s_damage_screen_response, scale, 0x44);

#endif
