/* Declares factories for collision agents that track a single contact between a sphere and a box in either
   body order. */

#ifndef HAVOK_SPHERE_BOX_CREATION_H
#define HAVOK_SPHERE_BOX_CREATION_H

class c_havok_sphere_box_agent;
class c_havok_box_sphere_agent;

/* Allocate and return a sphere-box or box-sphere agent that keeps the contact manager and starts without
   a contact. contact_manager is the address of the object that assigns the contact ID.
   Both ignore the bodies and input. */
c_havok_sphere_box_agent *__cdecl havok_sphere_box_agent_create(
	long body_a, long body_b, long input, long contact_manager);
c_havok_box_sphere_agent *__cdecl havok_box_sphere_agent_create(
	long body_a, long body_b, long input, long contact_manager);

#endif
