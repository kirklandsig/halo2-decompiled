/* The sphere pair agent tracks one contact. A closest point query can also run without the agent. */

#ifndef HAVOK_SPHERE_SPHERE_CLOSEST_H
#define HAVOK_SPHERE_SPHERE_CLOSEST_H

class c_havok_sphere_pair_agent;
struct s_havok_sphere_contact_body;
struct s_havok_contact_query_input;
class c_havok_sphere_contact_collector;

/* Creates an agent for two spheres with no contact yet.
   Only the contact manager is used. */
c_havok_sphere_pair_agent *__cdecl havok_sphere_sphere_agent_create(
	long first_side, long second_side, long collision_input, long contact_manager);

/* For a gap below tolerance, report a point on the second sphere with the signed gap in w.
   The normal points toward the first centre and defaults to positive X for coincident centres. */
void __cdecl havok_sphere_sphere_closest_points(
	s_havok_sphere_contact_body const *first_body, s_havok_sphere_contact_body const *second_body,
	s_havok_contact_query_input const *input, c_havok_sphere_contact_collector *collector);

#endif
