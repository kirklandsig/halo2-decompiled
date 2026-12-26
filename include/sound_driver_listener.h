/* The driver receives one listener at the origin. The game has already placed
   the sounds relative to each player. */

#ifndef SOUND_DRIVER_LISTENER_H
#define SOUND_DRIVER_LISTENER_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_sound_listener_environment;
struct s_sound_listener
{
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f velocity;
	long environment_count;
	s_sound_listener_environment const *environments;
};

CHECK_SIZE(s_sound_listener, 0x38);
CHECK_OFFSET(s_sound_listener, environment_count, 0x30);

#endif
