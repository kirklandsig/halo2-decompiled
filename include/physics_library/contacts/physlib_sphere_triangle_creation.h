/* Factories create collision agents for a sphere and triangle in either order.
   Each agent caches the barycentric terms used to project the sphere center onto the triangle.
   physlib_sphere_triangle_get_contact tests one such pair for a contact. It needs only the terms, not the agent.
   The sphere welder (physlib_sphere_contact_welding.cpp) calls it for each nearby triangle
   that passes the collision filter. */

#ifndef PHYSLIB_SPHERE_TRIANGLE_CREATION_H
#define PHYSLIB_SPHERE_TRIANGLE_CREATION_H

class c_physlib_sphere_triangle_agent;
struct s_physlib_transform_agent_side;
struct s_physlib_sphere_query_triangle;
struct s_physlib_transform_factory_table;
class c_physlib_triangle_sphere_agent;
class c_physlib_shape_type_view;
struct s_physlib_sphere_triangle_test_body;
struct s_physlib_contact_query_input;
struct s_physlib_sphere_triangle_test_contact;

/* Creates an agent for a sphere and a triangle in the order given by the factory's arguments.
   Both factories use only the triangle and contact_owner, the address of the contact manager
   that assigns contact IDs. The triangle must have nonzero area.
   The new agent starts without a contact. */
c_physlib_sphere_triangle_agent *__cdecl physlib_sphere_triangle_agent_create(
	s_physlib_transform_agent_side const *sphere_body, s_physlib_sphere_query_triangle const **triangle_body,
	s_physlib_transform_factory_table **collision_input, long contact_owner);
c_physlib_triangle_sphere_agent *__cdecl physlib_triangle_sphere_agent_create(
	s_physlib_sphere_query_triangle const **triangle_body, c_physlib_shape_type_view **sphere_body,
	s_physlib_transform_factory_table **collision_input, long contact_owner);

enum e_physlib_sphere_triangle_contact
{
	_physlib_sphere_triangle_miss = 0,
	_physlib_sphere_triangle_face = 1,
	_physlib_sphere_triangle_edge_or_corner = 2
};

/* Finds the contact of a sphere with a rounded triangle, which extends by its own radius in every direction.
   Distinguishes face hits from edge or corner hits.
   The triangle must have nonzero area. The terms come from physlib_triangle_prepare_barycentric_terms
   with the same local corners in the same order.
   A gap at or above tolerance returns 0 and leaves contact untouched. A face projection returns 1
   if all three barycentric weights (one per corner) exceed -0.001. An edge or corner hit returns 2.
   The world point holds the signed gap in w. The normal points toward the sphere center.
   At zero face distance the corner order determines the normal. */
int __cdecl physlib_sphere_triangle_get_contact(
	s_physlib_sphere_triangle_test_body const *sphere_body, s_physlib_sphere_triangle_test_body const *triangle_body,
	s_physlib_contact_query_input const *input, float const *terms,
	s_physlib_sphere_triangle_test_contact *contact);

#endif
