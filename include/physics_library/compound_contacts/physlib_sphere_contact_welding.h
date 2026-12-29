/* The sphere welder updates the contacts of a sphere with a collection of shapes, such as a surface made of
   triangles. It keeps triangle face contacts. It discards an edge or corner contact that lies behind the
   plane of a closer or equally close contact, or in front of it by no more than the plane tolerance.
   A contact that penetrates deeper than 0.1 always stays. Other shapes report their contacts directly. */

#ifndef PHYSLIB_SPHERE_CONTACT_WELDING_H
#define PHYSLIB_SPHERE_CONTACT_WELDING_H

class c_physlib_sphere_welder;

/* Makes a welder that keeps child agents to test nearby parts of the collection against the sphere.
   The agents share the contact manager, which assigns contact IDs. contact_manager is its address.
   The factory ignores the bodies and input. */
c_physlib_sphere_welder *__cdecl physlib_sphere_welder_create(long body_a, long body_b, long input,
	long contact_manager);

#endif
