#ifndef ACTOR_MOVEMENT_GOALS_H
#define ACTOR_MOVEMENT_GOALS_H

/* Sending an actor to a point (src/actor_movement_goals.cpp). */

#include "path_point_positions.h"

/* Makes point the actor's goal and returns whether it has a way there. target_index is the path sector of the
   point (only a flying actor can do without one), unknown the object the actor goes to or NONE; with unknown2
   set the actor passes through the point without stopping. */
bool actor_set_point_goal(long actor_index, s_path_node_position const *point, long target_index, long unknown, bool unknown2);

#endif
