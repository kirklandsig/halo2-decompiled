/* The dispatcher groups shape types that can share collision handlers. */

#ifndef HAVOK_DISPATCHER_TYPE_HIERARCHY_H
#define HAVOK_DISPATCHER_TYPE_HIERARCHY_H

struct s_havok_collision_dispatcher;

/* Let specific shapes use more general handlers, such as convex handlers for boxes and tree handlers for MOPPs. */
void __cdecl havok_register_default_alternate_types(s_havok_collision_dispatcher *table);

#endif
