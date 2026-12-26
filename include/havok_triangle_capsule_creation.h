/* The collision dispatcher uses this factory when the triangle comes before the capsule. */

#ifndef HAVOK_TRIANGLE_CAPSULE_CREATION_H
#define HAVOK_TRIANGLE_CAPSULE_CREATION_H

class c_havok_triangle_capsule_agent;
struct s_havok_capsule_query_triangle;
class c_havok_transform_type_view;
struct s_havok_transform_factory_table;

/* Returns a new collision agent for a triangle followed by a capsule.
   The agent measures the triangle once and can track three contact IDs.
   The factory ignores capsule_body and dispatcher. */
c_havok_triangle_capsule_agent *__cdecl havok_triangle_capsule_agent_create(
	s_havok_capsule_query_triangle const **triangle_body, c_havok_transform_type_view **capsule_body,
	s_havok_transform_factory_table **dispatcher, long contact_manager);

#endif
