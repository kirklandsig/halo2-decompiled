/* A multisphere is a shape made of up to eight spheres. Its handlers cover every other shape kind.
   A later registration replaces them for the pairs it covers, such as a multisphere and a triangle. */

#ifndef PHYSLIB_MULTISPHERE_REGISTRATION_H
#define PHYSLIB_MULTISPHERE_REGISTRATION_H

struct s_physlib_collision_dispatcher;

/* Registers the agent factories and queries that test a multisphere against another shape, for either body order.
   _physlib_shape_type_multisphere (9) selects a multisphere. The wildcard _physlib_shape_type_all (-1)
   covers types 1 through 31 on the other side. The multisphere-first order is registered last,
   so two multispheres use the ordinary handlers. */
void __cdecl physlib_multisphere_agent_register(s_physlib_collision_dispatcher *table);

#endif
