/* Creates the collision agent for a triangle and a capsule, in that order. The dispatcher calls this factory. */

#ifndef PHYSLIB_TRIANGLE_CAPSULE_CREATION_H
#define PHYSLIB_TRIANGLE_CAPSULE_CREATION_H

class c_physlib_triangle_capsule_agent;
struct s_physlib_capsule_query_triangle;
class c_physlib_shape_type_view;
struct s_physlib_transform_factory_table;

/* Returns a new collision agent for a triangle followed by a capsule.
   The agent measures the triangle once and can track three contact IDs.
   Each body starts with a pointer to its shape. contact_manager holds the address of the manager
   that assigns the contact IDs.
   The factory ignores the capsule and the collision input. The first word of the collision input
   points to the dispatcher. */
c_physlib_triangle_capsule_agent *__cdecl physlib_triangle_capsule_agent_create(
	s_physlib_capsule_query_triangle const **triangle_body, c_physlib_shape_type_view **capsule_body,
	s_physlib_transform_factory_table **collision_input, long contact_manager);

#endif
