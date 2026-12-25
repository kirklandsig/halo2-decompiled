/* The collision dispatcher uses this factory when the triangle comes before the capsule. */

#ifndef HAVOK_TRIANGLE_CAPSULE_CREATION_H
#define HAVOK_TRIANGLE_CAPSULE_CREATION_H

class c_havok_triangle_capsule_agent;
struct s_havok_capsule_query_triangle;
class c_havok_transform_type_view;
struct s_havok_transform_factory_table;

/* The agent can track three contacts using IDs from the pair's contact manager. */
c_havok_triangle_capsule_agent *__cdecl havok_triangle_capsule_agent_create(
	s_havok_capsule_query_triangle const **description, c_havok_transform_type_view **other,
	s_havok_transform_factory_table **dispatcher, long manager);

#endif
