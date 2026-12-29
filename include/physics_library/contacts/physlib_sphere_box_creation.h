/* Declares factories for collision agents that track a single contact between a sphere and a box in either
   body order. */

#ifndef PHYSLIB_SPHERE_BOX_CREATION_H
#define PHYSLIB_SPHERE_BOX_CREATION_H

class c_physlib_sphere_box_agent;
class c_physlib_box_sphere_agent;

/* Allocate and return a sphere-box or box-sphere agent that keeps the contact manager and starts without
   a contact. contact_manager is the address of the object that assigns the contact ID.
   Both ignore the bodies and input. */
c_physlib_sphere_box_agent *__cdecl physlib_sphere_box_agent_create(
	long body_a, long body_b, long input, long contact_manager);
c_physlib_box_sphere_agent *__cdecl physlib_box_sphere_agent_create(
	long body_a, long body_b, long input, long contact_manager);

#endif
