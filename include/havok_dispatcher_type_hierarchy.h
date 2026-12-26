/* The dispatcher groups shape types that can share collision handlers. */

#ifndef HAVOK_DISPATCHER_TYPE_HIERARCHY_H
#define HAVOK_DISPATCHER_TYPE_HIERARCHY_H

struct s_havok_collision_dispatcher;

/* The game registers these alternatives before installing the pair handlers.
   Boxes can use convex handlers and MOPPs can use tree handlers. */
void __cdecl havok_register_default_alternate_types(s_havok_collision_dispatcher *table);

#endif
