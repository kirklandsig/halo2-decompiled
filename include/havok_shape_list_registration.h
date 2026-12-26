/* The collision dispatcher handles a shape list on either side of a pair. */

#ifndef HAVOK_SHAPE_LIST_REGISTRATION_H
#define HAVOK_SHAPE_LIST_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Register list agents against shape types 1 through 31 in both orders. One-time queries use the
   collection handlers for the same order. */
void __cdecl havok_shape_list_agent_register(s_havok_collision_dispatcher *table);

#endif
