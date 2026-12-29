/* The collision dispatcher needs a MOPP handler for either body order. A MOPP stores a collision tree as a
   sequence of commands. */

#ifndef PHYSLIB_MOPP_REGISTRATION_H
#define PHYSLIB_MOPP_REGISTRATION_H

struct s_physlib_collision_dispatcher;

/* Registers the MOPP collision agents and queries for either body order. For two MOPPs a factory of its own
   creates an agent that searches the tree with more bytes of commands, and the first tree on a tie.
   Queries made without an agent always search the second tree in this case. */
void __cdecl physlib_mopp_agent_register(s_physlib_collision_dispatcher *dispatcher);

#endif
