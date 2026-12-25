/* The collision dispatcher needs a MOPP handler for either body order. */

#ifndef HAVOK_MOPP_REGISTRATION_H
#define HAVOK_MOPP_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Type 19 denotes a MOPP. The specific pair overrides the wildcard registrations for two MOPPs. */
void __cdecl havok_mopp_agent_register(s_havok_collision_dispatcher *table);

#endif
