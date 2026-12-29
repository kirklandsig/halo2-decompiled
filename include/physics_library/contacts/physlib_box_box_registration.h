/* Tells the collision dispatcher which functions handle a pair of boxes (shape type 6). */

#ifndef PHYSLIB_BOX_BOX_REGISTRATION_H
#define PHYSLIB_BOX_BOX_REGISTRATION_H

struct s_physlib_collision_dispatcher;

/* Registers the agent factory, overlap test and closest-point query for two boxes.
   It also registers the general linear cast, which sweeps one box along a path. */
void __cdecl physlib_box_box_agent_register(s_physlib_collision_dispatcher *table);

#endif
