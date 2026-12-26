/* Scripts use the scenario's cutscene flags to place objects, players and effects.
   Camera points tell the scripted camera where to stand and which way to look. */

#ifndef CUTSCENE_POINTS_H
#define CUTSCENE_POINTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum { k_cutscene_camera_angle_count = 3 };

/* A flag in the scenario gives a world position and a facing direction in radians. */
struct s_cutscene_flag
{
	byte unknown00[0x24];
	point3f position;
	real yaw;
	real pitch;
};
CHECK_SIZE(s_cutscene_flag, 0x38);
CHECK_OFFSET(s_cutscene_flag, position, 0x24);

/* A scenario camera point can also give a position and orientation relative to an object. */
struct s_cutscene_camera_point
{
	short flags;
	short type; /* e_camera_point_type determines how the camera follows the object */
	byte unknown04[0x28 - 0x4];
	point3f position;
	real orientation[k_cutscene_camera_angle_count]; /* yaw, pitch and roll in radians */
};
CHECK_SIZE(s_cutscene_camera_point, 0x40);
CHECK_OFFSET(s_cutscene_camera_point, position, 0x28);

#endif
