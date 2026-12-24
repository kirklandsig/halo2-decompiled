#ifndef ACTOR_MOVEMENT_GOALS_H
#define ACTOR_MOVEMENT_GOALS_H

/* This interface gives an actor a point to move to. */

#include "path_point_positions.h"

/* target_index is the path sector, required unless the actor flies. unknown is the target object
   or NONE. unknown2 permits passing through the point. An unchanged goal returns true without
   checking the route again unless a path update is due. */
bool actor_set_point_goal(long actor_index, s_path_node_position const *point, long target_index, long unknown, bool unknown2);

#endif
