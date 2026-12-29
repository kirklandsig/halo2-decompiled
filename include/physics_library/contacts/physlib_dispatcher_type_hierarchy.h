/* The collision dispatcher in physlib_agent_table.h chooses handlers by the two shape types.
   The default rules let one shape type use handlers registered for another. */

#ifndef PHYSLIB_DISPATCHER_TYPE_HIERARCHY_H
#define PHYSLIB_DISPATCHER_TYPE_HIERARCHY_H

struct s_physlib_collision_dispatcher;

/* Registers the default rules for sharing collision handlers between shape types.
   The game calls this before installing the pair handlers.
   Boxes can use convex handlers. A MOPP stores a collision tree as a sequence of commands
   and can use tree handlers. */
void __cdecl physlib_register_default_alternate_types(s_physlib_collision_dispatcher *table);

#endif
