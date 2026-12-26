/* The collision dispatcher needs a MOPP handler for either body order. A MOPP stores a collision tree as a
   sequence of commands. */

#ifndef HAVOK_MOPP_REGISTRATION_H
#define HAVOK_MOPP_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Registers the MOPP collision agents and queries for either body order. For two MOPPs a factory of its own
   creates an agent that searches the tree with more bytes of commands, and the first tree on a tie.
   Queries made without an agent always search the second tree in this case. */
void __cdecl havok_mopp_agent_register(s_havok_collision_dispatcher *dispatcher);

#endif
