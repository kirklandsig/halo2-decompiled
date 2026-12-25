/* Creating the agent that is kept for a capsule and a triangle, in that order. */

#ifndef HAVOK_CAPSULE_TRIANGLE_CREATION_H
#define HAVOK_CAPSULE_TRIANGLE_CREATION_H

class c_havok_capsule_triangle_agent;
struct s_havok_transform_agent_side;
struct s_havok_capsule_query_triangle;
struct s_havok_transform_factory_table;

/* The first handler of the pair in the collision dispatcher. The agent measures the edges and the area of
   the triangle when it is built. manager is the contact manager of the pair, which gives out the
   contact ids. */
c_havok_capsule_triangle_agent *__cdecl havok_capsule_triangle_agent_create(
	s_havok_transform_agent_side const *description, s_havok_capsule_query_triangle const **other,
	s_havok_transform_factory_table **dispatcher, long manager);

#endif
