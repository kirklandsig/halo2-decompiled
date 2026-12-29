/* The collision dispatcher handles a shape list on either side of a pair. */

#ifndef PHYSLIB_SHAPE_LIST_REGISTRATION_H
#define PHYSLIB_SHAPE_LIST_REGISTRATION_H

struct s_physlib_collision_dispatcher;

/* Register list agents against shape types 1 through 31 in both orders. One-time queries use the
   collection handlers for the same order. For two lists the second registration wins, installing
   the handlers that take the list second. */
void __cdecl physlib_shape_list_agent_register(s_physlib_collision_dispatcher *table);

#endif
