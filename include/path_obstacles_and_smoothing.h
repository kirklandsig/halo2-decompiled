/* The list of circular obstacles on the ground plane that a path is steered around
   (path_obstacles_and_smoothing.cpp). */

#ifndef PATH_OBSTACLES_AND_SMOOTHING_H
#define PATH_OBSTACLES_AND_SMOOTHING_H

#include "base_definitions.h"
#include "real_math_types.h"

/* An obstacle (0x14 bytes). Bits of flags: 0 for a biped moving ahead in the path's direction, or for the
   attractor of the path; 3 for an object that can be shot out of the way; 4 to 8 for how an actor can deal
   with the object: smash it, jump over it, vault it, climb it, leap onto it; 9 for a friendly vehicle
   driving ahead. */
struct s_obstacle
{
	word flags;
	/* the group of overlapping obstacles it is in */
	short group;
	long object_index;
	point2f center;
	real radius;
};

/* The obstacles (0x50c bytes). flag0_count and flag3_count are how many have bit 0 and bit 3 set. */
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
