/* The factory creates a multisphere, a collision shape made of up to eight spheres.
   allocated_primitive_shapes.h declares the shape and its description. */

#ifndef PHYSLIB_MULTISPHERE_FACTORY_H
#define PHYSLIB_MULTISPHERE_FACTORY_H

class c_physlib_allocated_sphere_set;
struct s_physlib_sphere_set_info;

/* Creates a multisphere shape with its own copy of the sphere centers and radii.
   The description must fit in the eight sphere slots. The constructor copies the count without checking it. */
c_physlib_allocated_sphere_set *__cdecl physlib_multisphere_type_create(s_physlib_sphere_set_info const &info);

#endif
