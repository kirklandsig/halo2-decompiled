/* Havok tests a wrapper for collisions by substituting its child at the same placement and shape key. */

#ifndef HAVOK_WRAPPED_CHILD_AGENT_H
#define HAVOK_WRAPPED_CHILD_AGENT_H

struct s_havok_collision_dispatcher;

/* The dispatcher accepts the wrapper (type 0x14) on either side. A type of -1 matches any shape. */
void __cdecl havok_wrapped_child_agent_register(s_havok_collision_dispatcher *table);

#endif
