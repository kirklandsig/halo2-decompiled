/* The sound system's listener for each of the four local player slots. The record is called a camera here
   because it follows the player's camera. sound_playback.cpp calls the same record s_sound_listener.
   The sound system uses the active cameras as its listeners. */

#ifndef LOCAL_CAMERAS_H
#define LOCAL_CAMERAS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "sound_playback.h"

struct s_sound_system_clock_view;

/* sound_listeners_update stores one listener per local slot. In a following view a vehicle seat can move
   the listener toward the rider's head. An empty slot gets NONE for leaf and cluster but keeps its active flag. */
struct s_local_camera
{
	long leaf_index;
	short cluster_index;
	bool active;
	byte is_in_fog;  /* Nonzero when the listener lies in the cluster's fog and the fog has a material.
	                    Sound voices treat that listener as submerged. */
	union
	{
		transform4x3f matrix;
		struct
		{
			real transform_scale;  /* The scale of matrix, set to 1 by sound_listeners_update. */
			vector3f forward;
			vector3f left;
			vector3f up;
			point3f position;
		};
	};
	vector3f velocity;  /* In the listener's frame. */
};

CHECK_SIZE(s_local_camera, 0x48);
CHECK_OFFSET(s_local_camera, matrix, 0x8);
CHECK_OFFSET(s_local_camera, cluster_index, 4);
CHECK_OFFSET(s_local_camera, forward, 0xc);
CHECK_OFFSET(s_local_camera, left, 0x18);
CHECK_OFFSET(s_local_camera, position, 0x30);
CHECK_OFFSET(s_local_camera, velocity, 0x3c);

/* The listener array within the sound system globals. The range test in sound_spatialization.cpp
   walks it from eight bytes earlier to match the original's code. */
struct s_local_cameras
{
	byte unknown00[0x88];
	s_local_camera cameras[k_sound_listener_count];
};

extern s_sound_system_clock_view *g_sound_system_globals;

/* Returns the camera for a local slot from 0 to k_sound_listener_count - 1, even if inactive.
   The slot is unchecked. NONE is not a valid argument. */
static inline s_local_camera *local_camera_get(long local_player_index)
{
	return &((s_local_cameras *)g_sound_system_globals)->cameras[local_player_index];
}

/* Returns the first assigned player's camera, or null if no player is assigned or that camera is inactive. */
s_local_camera *local_camera_get_first_player(void);

#endif
