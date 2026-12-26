/* The sphere welder keeps triangle face contacts and removes redundant edge and corner contacts. */

#ifndef HAVOK_SPHERE_CONTACT_WELDING_H
#define HAVOK_SPHERE_CONTACT_WELDING_H

class c_havok_sphere_welder;

/* Child agents share the contact manager. The factory ignores the bodies and input. */
c_havok_sphere_welder *__cdecl havok_sphere_welder_create(long body_a, long body_b, long input, long contact_manager);

#endif
