/* PATH_OBSTACLES_AND_SMOOTHING.H: the list of circular obstacles on the ground plane that
   a path is steered around (path_obstacles_and_smoothing.cpp) */

#ifndef PATH_OBSTACLES_AND_SMOOTHING_H
#define PATH_OBSTACLES_AND_SMOOTHING_H

#include "base_definitions.h"
#include "real_math_types.h"

/* an obstacle (0x14 bytes) */
struct s_obstacle
{
	word flags;
	/* the group of overlapping obstacles it is in */
	short group;
	long object_index;
	point2f center;
	real radius;
};

/* the obstacles (0x50c bytes) */
struct s_obstacle_list
{
	short group_count;
	short count;
	short flag0_count;
	short flag3_count;
	byte unknown08[4];
	s_obstacle obstacles[64];
};

short obstacle_list_find_containing(s_obstacle_list const *list, short ignore_index, point2f const *point, real radius);

#endif
