/* A multisphere is a shape made of up to eight spheres. Its handlers provide a fallback against every other
   shape kind. */

#ifndef HAVOK_MULTISPHERE_REGISTRATION_H
#define HAVOK_MULTISPHERE_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Registers the agent factories and queries that test a multisphere against another shape, for either body order.
   Type 9 selects a multisphere. The wildcard -1 covers types 1 through 31 on the other side. The second
   registration gives two multispheres the ordinary handlers in place of the swapped ones. */
void __cdecl havok_multisphere_agent_register(s_havok_collision_dispatcher *table);

#endif
