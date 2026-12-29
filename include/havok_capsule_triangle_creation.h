/* Creating the agent that is kept for a capsule and a triangle, in that order. */

#ifndef HAVOK_CAPSULE_TRIANGLE_CREATION_H
#define HAVOK_CAPSULE_TRIANGLE_CREATION_H

class c_havok_capsule_triangle_agent;
struct s_havok_transform_agent_side;
struct s_havok_capsule_query_triangle;
struct s_havok_transform_factory_table;

/* Creates and returns the collision agent for a capsule and a triangle, in that order.
   The agent caches the triangle's edge and area measures and keeps the pair's contact manager.
   The first word of triangle_side points to the triangle shape.
   Creation ignores the capsule and the collision input. The first word of the collision input
   points to the dispatcher. */
c_havok_capsule_triangle_agent *__cdecl havok_capsule_triangle_agent_create(
	s_havok_transform_agent_side const *capsule_side, s_havok_capsule_query_triangle const **triangle_side,
	s_havok_transform_factory_table **collision_input, long contact_manager);

#endif
