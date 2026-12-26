/* Allocates the scripted camera state at startup. */

#ifndef CAMERA_LIFECYCLE_H
#define CAMERA_LIFECYCLE_H

#include "base_definitions.h"
#include "layout_checks.h"

// The rest of the camera modes are laid out in cutscene_camera_motion.cpp.
struct s_camera_scripting_storage
{
	byte unknown00[4];
	struct
	{
		real time;
		real duration;
		real start;
		real target;
	} field_of_view;
	byte unknown14[0x78 - 0x14];
};
CHECK_SIZE(s_camera_scripting_storage, 0x78);
CHECK_OFFSET(s_camera_scripting_storage, field_of_view, 4);

/* Clears the local camera entries and allocates the scripted camera's state and its enable flag. Both lie
   in the game state, so they are saved and restored with the game. */
void camera_initialize(void);

/* Resets the local camera entries and disables scripted camera control when leaving a map. */
void camera_clear_map_state(void);

extern s_camera_scripting_storage *g_camera_scripting_globals;

#endif
