/* The list of circular obstacles on the ground plane that a path is steered around
   (path_obstacles_and_smoothing.cpp). */

#ifndef PATH_OBSTACLES_AND_SMOOTHING_H
#define PATH_OBSTACLES_AND_SMOOTHING_H

#include "base_definitions.h"
#include "real_math_types.h"

/* Each obstacle takes 0x14 bytes. Bit 0 lets a retry ignore a biped moving ahead or the attractor.
   A retry can reassign bit 0 to destructible objects (bit 3) in one group. Bit 1 marks overlap with
   the goal. Bits 4 through 8 allow smashing, jumping over, vaulting, climbing and leaping onto the
   object, respectively. Bit 9 marks a friendly vehicle driving ahead. */
struct s_obstacle
{
	word flags;
	/* the group of overlapping obstacles it is in */
	short group;
	long object_index;
	point2f center;
	real radius;
};

/* The obstacles (0x50c bytes). flag0_count and flag3_count count bits 0 and 3 at insertion.
   Changing the flags during a retry leaves these counts unchanged. */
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
