/* The sphere welder filters contacts with a collection of triangles. */

#ifndef HAVOK_SPHERE_CONTACT_WELDING_H
#define HAVOK_SPHERE_CONTACT_WELDING_H

class c_havok_sphere_welder;

/* The fourth factory argument supplies the contact manager for the child agents. */
c_havok_sphere_welder *__cdecl havok_sphere_welder_create(long body_a, long body_b, long input, long value);

#endif
