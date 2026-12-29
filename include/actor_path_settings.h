/* These settings tell the path search which surfaces and obstacles an actor can cross. */

#ifndef ACTOR_PATH_SETTINGS_H
#define ACTOR_PATH_SETTINGS_H

#include "base_definitions.h"
#include "path.h"

/* Fills settings with the path links, jump classes, movement markers and obstacle priorities
   the actor can use, plus its transition object, the obstacle it last tried to cross. A path link leads from one
   sector to another (s_pathfinding_link). Restricts the character's links by the script override, otherwise by
   the squad order or its style, and always allows edges. Drivers take only the vehicle's obstacle ignore priority
   and the lowest jump class. Always returns true. */
bool actor_build_path_settings(long actor_index, s_path_settings *settings);

#endif
