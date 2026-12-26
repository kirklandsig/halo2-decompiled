/* The sphere and triangle agents cache the triangle's barycentric terms in either body order. */

#ifndef HAVOK_SPHERE_TRIANGLE_CREATION_H
#define HAVOK_SPHERE_TRIANGLE_CREATION_H

class c_havok_sphere_triangle_agent;
struct s_havok_transform_agent_side;
struct s_havok_sphere_query_triangle;
struct s_havok_transform_factory_table;
class c_havok_triangle_sphere_agent;
class c_havok_transform_type_view;
struct s_havok_sphere_triangle_test_body;
struct s_havok_contact_query_input;
struct s_havok_sphere_triangle_test_contact;

/* Both factories use only the triangle and contact owner. The triangle must have nonzero area.
   The new agent starts without a contact. */
c_havok_sphere_triangle_agent *__cdecl havok_sphere_triangle_agent_create(
	s_havok_transform_agent_side const *sphere_body, s_havok_sphere_query_triangle const **triangle_body,
	s_havok_transform_factory_table **dispatcher, long contact_owner);
c_havok_triangle_sphere_agent *__cdecl havok_triangle_sphere_agent_create(
	s_havok_sphere_query_triangle const **triangle_body, c_havok_transform_type_view **sphere_body,
	s_havok_transform_factory_table **dispatcher, long contact_owner);

/* What havok_sphere_triangle_get_contact returns. */
enum
{
	_havok_sphere_triangle_miss = 0,
	_havok_sphere_triangle_face = 1,
	_havok_sphere_triangle_edge_or_corner = 2
};

/* Use the terms computed from the triangle's local corners in the same order. Return 0 without writing
   contact if the gap reaches or exceeds tolerance. Return 1 for a face projection, allowing a margin
   of 0.001 on each barycentric weight, or 2 for an edge or corner. The world point on the rounded
   triangle holds the signed gap in w. At zero face distance the corner order determines the normal. */
int __cdecl havok_sphere_triangle_get_contact(
	s_havok_sphere_triangle_test_body const *sphere_body, s_havok_sphere_triangle_test_body const *triangle_body,
	s_havok_contact_query_input const *input, float const *terms,
	s_havok_sphere_triangle_test_contact *contact);

#endif
