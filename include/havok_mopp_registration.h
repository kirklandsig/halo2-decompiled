/* The collision dispatcher needs a MOPP handler for either body order. */

#ifndef HAVOK_MOPP_REGISTRATION_H
#define HAVOK_MOPP_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* For two MOPPs, install a separate factory that searches the tree with more code bytes.
   A tie selects the first tree. Queries made without an agent always search the second tree in this case. */
void __cdecl havok_mopp_agent_register(s_havok_collision_dispatcher *dispatcher);

#endif
