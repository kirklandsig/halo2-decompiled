/* Allocates the scripted camera state at startup. */

#ifndef CAMERA_LIFECYCLE_H
#define CAMERA_LIFECYCLE_H

struct s_camera_scripting_storage;

/* Clears the local camera entries and allocates the scripted camera's state and its enable flag. Both lie
   in the game state, so they are saved and restored with the game. */
void camera_initialize(void);

/* Resets the local camera entries and disables scripted camera control when leaving a map. */
void camera_clear_map_state(void);

extern s_camera_scripting_storage *g_camera_scripting_globals;

#endif
