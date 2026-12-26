/* Tells the collision dispatcher which functions handle a pair of boxes (shape type 6). */

#ifndef HAVOK_BOX_BOX_REGISTRATION_H
#define HAVOK_BOX_BOX_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Registers the box tests and the general linear cast for this pair. */
void __cdecl havok_box_box_agent_register(s_havok_collision_dispatcher *table);

#endif
