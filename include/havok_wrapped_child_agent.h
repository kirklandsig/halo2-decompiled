/* Havok tests a wrapper for collisions by substituting its child at the same placement and shape key,
   the key that identifies a child inside a compound shape. */

#ifndef HAVOK_WRAPPED_CHILD_AGENT_H
#define HAVOK_WRAPPED_CHILD_AGENT_H

struct s_havok_collision_dispatcher;

/* Registers collision handlers for the wrapper (type 0x14) paired with any shape on either side.
   The wildcard -1 covers types 1 through 31. When the other shape is convex or a sphere, a later
   registration puts a welder in place of these handlers. A welder is the agent, the object that finds
   the contacts of a pair of shapes, for a wrapped tree of many shapes. It discards the edge and
   vertex contacts that contacts on neighboring shapes hide. */
void __cdecl havok_wrapped_child_agent_register(s_havok_collision_dispatcher *table);

#endif
