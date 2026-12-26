/* The sound system keeps a camera for each of the four local player slots.
   It uses the active cameras to locate the listeners. */

#ifndef LOCAL_CAMERAS_H
#define LOCAL_CAMERAS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_sound_system_clock_view;
extern s_sound_system_clock_view *g_sound_system_globals;

/* The index field identifies the listener's cluster for sound transmission. */
struct s_local_camera
{
	long leaf_index;
	short index;
	bool active;
	byte unknown07[0x18 - 7];
	vector3f left;
	byte unknown24[0x30 - 0x24];
	point3f position;
	byte unknown3c[0x48 - 0x3c];
};

CHECK_SIZE(s_local_camera, 0x48);
CHECK_OFFSET(s_local_camera, left, 0x18);
CHECK_OFFSET(s_local_camera, position, 0x30);

struct s_local_cameras
{
	byte unknown00[0x88];
	s_local_camera cameras[4];
};

static inline s_local_camera *local_camera_get(long index)
{
	return &((s_local_cameras *)g_sound_system_globals)->cameras[index];
}

/* If the first assigned player's camera is inactive, the lookup stops and returns null. */
s_local_camera *local_camera_get_first_player(void);

#endif
