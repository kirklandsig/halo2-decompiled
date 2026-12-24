#ifndef ACTOR_MOVEMENT_GOALS_H
#define ACTOR_MOVEMENT_GOALS_H

#include "path_point_positions.h"

/* has the actor move to point (near target_index); false when it has
   nowhere to go */
bool actor_set_point_goal(long actor_index, s_path_node_position const *point, long target_index, long unknown, bool unknown2);

#endif
