/* The sphere factory allocates a shape with the user value and radius from its description. */

#ifndef PHYSLIB_SPHERE_TYPE_CREATE_H
#define PHYSLIB_SPHERE_TYPE_CREATE_H

class c_physlib_allocated_sphere;
struct s_physlib_rounded_primitive_settings;

c_physlib_allocated_sphere *__cdecl physlib_sphere_type_create(s_physlib_rounded_primitive_settings const &info);

#endif
