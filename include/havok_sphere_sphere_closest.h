/* Closest point queries report a point on the second sphere when the gap between the surfaces is less than
   the tolerance. */

#ifndef HAVOK_SPHERE_SPHERE_CLOSEST_H
#define HAVOK_SPHERE_SPHERE_CLOSEST_H

class c_havok_sphere_pair_agent;
struct s_havok_sphere_contact_body;
struct s_havok_sphere_contact_input;
class c_havok_sphere_contact_collector;

/* The agent stores the contact owner's address from value and starts with contact index -1. */
c_havok_sphere_pair_agent *__cdecl havok_sphere_sphere_agent_create(
	long first_side, long second_side, long collision_input, long value);

void __cdecl havok_sphere_sphere_closest_points(
	s_havok_sphere_contact_body const *a, s_havok_sphere_contact_body const *b,
	s_havok_sphere_contact_input const *input, c_havok_sphere_contact_collector *collector);

#endif
