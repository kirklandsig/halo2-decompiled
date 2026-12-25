/* Phantom shapes report overlaps without generating contacts. */

#ifndef HAVOK_PHANTOM_AGENT_H
#define HAVOK_PHANTOM_AGENT_H

struct s_havok_collision_dispatcher;

/* The dispatcher accepts a phantom on either side of a pair with any shape type. */
void __cdecl havok_phantom_agent_register(s_havok_collision_dispatcher *table);

#endif
