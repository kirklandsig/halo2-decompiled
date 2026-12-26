/* Phantom shapes report overlaps without generating contacts. At entry and exit each phantom
   receives its own root body first and the other root second. */

#ifndef HAVOK_PHANTOM_AGENT_H
#define HAVOK_PHANTOM_AGENT_H

struct s_havok_collision_dispatcher;

/* Register either order against any shape. Overlap queries report the pair without a shape test.
   Closest point queries and linear casts report no hits. */
void __cdecl havok_phantom_agent_register(s_havok_collision_dispatcher *table);

#endif
