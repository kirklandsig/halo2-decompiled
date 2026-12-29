/* The physics library tests a wrapper, a shape that holds one child shape, for collisions by substituting the child at
   the same placement and shape key. The shape key identifies a child inside a compound shape. */

#ifndef PHYSLIB_WRAPPED_CHILD_AGENT_H
#define PHYSLIB_WRAPPED_CHILD_AGENT_H

struct s_physlib_collision_dispatcher;

/* Registers collision handlers for the wrapper (_physlib_shape_type_child_wrapper, 0x14) paired with any
   shape on either side. The wildcard _physlib_shape_type_all (-1) covers types 1 through 31.
   When the other shape is convex or a sphere, a later
   registration puts a welder in place of these handlers. A welder is the agent, the object that finds
   the contacts of a pair of shapes, for a wrapped tree of many shapes. It discards the edge and
   vertex contacts that contacts on neighboring shapes hide. */
void __cdecl physlib_wrapped_child_agent_register(s_physlib_collision_dispatcher *table);

#endif
