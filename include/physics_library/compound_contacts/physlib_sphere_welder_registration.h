/* Registers the sphere welder for a sphere (type 4) and a wrapped collection (type 20) in either order.
   The welder keeps triangle face contacts and filters out shallow edge and corner contacts
   already covered by a closer or equally close contact. */

#ifndef PHYSLIB_SPHERE_WELDER_REGISTRATION_H
#define PHYSLIB_SPHERE_WELDER_REGISTRATION_H

struct s_physlib_collision_dispatcher;

void __cdecl physlib_sphere_welder_register(s_physlib_collision_dispatcher *table);

#endif
