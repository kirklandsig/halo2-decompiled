/* These settings tell the path search which surfaces and obstacles an actor can cross. */

#ifndef ACTOR_PATH_SETTINGS_H
#define ACTOR_PATH_SETTINGS_H

#include "base_definitions.h"
#include "path.h"

/* Fills settings with the path links, jump classes, movement markers and obstacle priorities
   the actor can use, plus its transition object, an obstacle temporarily excluded from move selection.
   A movement link leads from one sector to another (s_pathfinding_link). The character's style says which links are
   allowed. A command script's style override narrows them if it lists links. Otherwise the squad order narrows them,
   or the order's own style if the order lists none. Edges are always allowed.
   Drivers use only the vehicle's obstacle ignore priority and the lowest jump class. Always returns true. */
bool actor_build_path_settings(long actor_index, s_path_settings *settings);

#endif
