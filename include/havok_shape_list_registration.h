/* The collision dispatcher handles a shape list on either side of a pair. */

#ifndef HAVOK_SHAPE_LIST_REGISTRATION_H
#define HAVOK_SHAPE_LIST_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Type 10 identifies a shape list. The dispatcher expands -1 to shape types 1 through 31. */
void __cdecl havok_shape_list_agent_register(s_havok_collision_dispatcher *table);

#endif
