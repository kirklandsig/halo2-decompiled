/* Startup and map changes reset the local cameras. The scripted camera keeps its view in saved game state. */

#ifndef CAMERA_LIFECYCLE_H
#define CAMERA_LIFECYCLE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

enum { k_camera_scripting_state_bytes = 0x78 };

/* The director reads this saved view. The mode selects the point, pan or animation data at the end
   of the record, as laid out in cutscene_camera_motion.cpp. */
struct s_camera_scripting_storage
{
	bool is_enabled;
	bool has_new_command; /* Cleared when the director takes the command. */
	short mode; /* See camera_scripting_view.h. */
	struct
	{
		real time; /* Seconds since the change began. */
		real duration; /* Seconds. */
		real start; /* Radians. */
		real target; /* Radians. Zero or a camera outside a playing cutscene uses the default angle. */
	} field_of_view;
	long ticks; /* Time left for a point transition or animation. Pans use their own clock. */
	point3f position;
	vector3f forward;
	vector3f up;
	long object_index; /* Object to follow, unit whose animation supplies the time or whose eyes we use, or NONE. */
	byte mode_state[k_camera_scripting_state_bytes - 0x40];
};
CHECK_SIZE(s_camera_scripting_storage, 0x78);
CHECK_OFFSET(s_camera_scripting_storage, field_of_view, 4);
CHECK_OFFSET(s_camera_scripting_storage, object_index, 0x3c);
CHECK_OFFSET(s_camera_scripting_storage, mode_state, 0x40);

extern s_camera_scripting_storage *g_camera_scripting_globals;

/* Clears the local camera entries and allocates the scripted camera's state and its enable flag. Both lie
   in the game state, so they are saved and restored with the game. */
void camera_initialize(void);

/* Clears the local cameras and the separate enable flag when leaving a map.
   Leaves g_camera_scripting_globals and its is_enabled field intact. */
void camera_clear_map_state(void);

#endif
