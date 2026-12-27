/* The shape factory allocates a collision shape with its own copy of the sphere centres and radii. */

#ifndef HAVOK_MULTISPHERE_FACTORY_H
#define HAVOK_MULTISPHERE_FACTORY_H

class c_havok_allocated_sphere_set;
struct s_havok_sphere_set_info;

/* Creates a multisphere shape with its own copy of the sphere centers and radii.
   The description must fit in the eight sphere slots. The constructor copies the count without checking it. */
c_havok_allocated_sphere_set *__cdecl havok_multisphere_type_create(s_havok_sphere_set_info const &info);

#endif
