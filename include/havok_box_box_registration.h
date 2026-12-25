/* Tells the collision dispatcher which functions handle a pair of boxes (shape type 6). */

#ifndef HAVOK_BOX_BOX_REGISTRATION_H
#define HAVOK_BOX_BOX_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Boxes have no linear cast of their own; they use the general one that other pairs use too. */
void __cdecl havok_box_box_agent_register(s_havok_collision_dispatcher *table);

#endif
