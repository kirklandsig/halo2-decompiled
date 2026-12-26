/* The places that a level names for its scripts: flags, to which scripts move players and objects or where an effect
   appears, and points for the scripted camera. */

#ifndef CUTSCENE_POINTS_H
#define CUTSCENE_POINTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* A flag gives a position and a direction. The angles are in radians. */
struct s_cutscene_flag
{
	byte unknown00[0x24];
	point3f position;
	real yaw;
	real pitch;
};
CHECK_SIZE(s_cutscene_flag, 0x38);
CHECK_OFFSET(s_cutscene_flag, position, 0x24);

/* A point where the scripted camera stands. orientation has the three angles of matrix4x3_from_euler_angles. */
struct s_cutscene_camera_point
{
	short flags;
	short type;
	byte unknown04[0x28 - 0x4];
	point3f position;
	real orientation[3];
};
CHECK_SIZE(s_cutscene_camera_point, 0x40);
CHECK_OFFSET(s_cutscene_camera_point, position, 0x28);

#endif
