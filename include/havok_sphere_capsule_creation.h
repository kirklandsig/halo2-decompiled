/* These agents track a single contact between a sphere and a capsule in either body order. */

#ifndef HAVOK_SPHERE_CAPSULE_CREATION_H
#define HAVOK_SPHERE_CAPSULE_CREATION_H

class c_havok_sphere_capsule_agent;
class c_havok_capsule_sphere_agent;

c_havok_sphere_capsule_agent *__cdecl havok_sphere_capsule_agent_create(
	long body_a, long body_b, long input, long value);
c_havok_capsule_sphere_agent *__cdecl havok_capsule_sphere_agent_create(
	long body_a, long body_b, long input, long value);

#endif
