/* These agents track a single contact between a sphere and a box in either body order. */

#ifndef HAVOK_SPHERE_BOX_CREATION_H
#define HAVOK_SPHERE_BOX_CREATION_H

class c_havok_sphere_box_agent;
class c_havok_box_sphere_agent;

c_havok_sphere_box_agent *__cdecl havok_sphere_box_agent_create(
	long body_a, long body_b, long input, long value);
c_havok_box_sphere_agent *__cdecl havok_box_sphere_agent_create(
	long body_a, long body_b, long input, long value);

#endif
