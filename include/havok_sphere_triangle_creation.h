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
struct s_havok_sphere_triangle_test_input;
struct s_havok_sphere_triangle_test_contact;

c_havok_sphere_triangle_agent *__cdecl havok_sphere_triangle_agent_create(
	s_havok_transform_agent_side const *description, s_havok_sphere_query_triangle const **other,
	s_havok_transform_factory_table **dispatcher, long contact_owner);
c_havok_triangle_sphere_agent *__cdecl havok_triangle_sphere_agent_create(
	s_havok_sphere_query_triangle const **description, c_havok_transform_type_view **other,
	s_havok_transform_factory_table **dispatcher, long contact_owner);

/* The test returns 0 when separation reaches or exceeds the tolerance. */
int __cdecl havok_sphere_triangle_get_contact(
	s_havok_sphere_triangle_test_body const *a, s_havok_sphere_triangle_test_body const *b,
	s_havok_sphere_triangle_test_input const *input, float const *terms,
	s_havok_sphere_triangle_test_contact *contact);

#endif
