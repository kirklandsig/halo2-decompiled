/* A constraint listens for events from its bodies. Its default callbacks ignore those events. */

#ifndef HAVOK_ENTITY_LISTENERS_H
#define HAVOK_ENTITY_LISTENERS_H
#include "havok_constraint_types.h"

/* The constraint's second base receives on_entity_destroyed on destruction and on_entity_removed on removal
   from the world. c_havok_constraint overrides on_entity_removed to ask its owning simulation island, the group
   of bodies solved together, to remove it. Contacts go back to the default and ignore the event. */
typedef s_havok_constraint_interface s_havok_entity_listener;

#endif
