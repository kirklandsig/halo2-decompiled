/* Registers the sphere welder for a sphere (type 4) and a wrapped collection (type 20) in either order.
   The welder keeps triangle face contacts and filters out shallow edge and corner contacts
   already covered by a closer or equally close contact. */

#ifndef HAVOK_SPHERE_WELDER_REGISTRATION_H
#define HAVOK_SPHERE_WELDER_REGISTRATION_H

struct s_havok_collision_dispatcher;

void __cdecl havok_sphere_welder_register(s_havok_collision_dispatcher *table);

#endif
