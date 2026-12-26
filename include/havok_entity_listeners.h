/* A constraint listens for events from its bodies. Its default callbacks ignore those events. */

#ifndef HAVOK_ENTITY_LISTENERS_H
#define HAVOK_ENTITY_LISTENERS_H
#include "havok_constraint_types.h"

/* The constraint's second base receives event_1 on destruction and event_2 on removal from the world.
   A joint overrides event_2 to ask its owning island to remove the joint. */
typedef s_havok_constraint_interface s_havok_entity_listener;

#endif
