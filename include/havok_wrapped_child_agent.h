/* Havok tests a wrapper for collisions by substituting its child at the same placement and shape key. */

#ifndef HAVOK_WRAPPED_CHILD_AGENT_H
#define HAVOK_WRAPPED_CHILD_AGENT_H

struct s_havok_collision_dispatcher;

/* Register the wrapper (type 0x14) on either side. The wildcard -1 covers types 1 through 31.
   The convex and sphere welders later replace these handlers for their own pairs. */
void __cdecl havok_wrapped_child_agent_register(s_havok_collision_dispatcher *table);

#endif
