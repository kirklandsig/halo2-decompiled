/* The sphere type descriptor uses this factory to allocate a sphere from its radius settings. */

#ifndef HAVOK_SPHERE_TYPE_CREATE_H
#define HAVOK_SPHERE_TYPE_CREATE_H

class c_havok_allocated_sphere;
struct s_havok_rounded_primitive_settings;

c_havok_allocated_sphere *__cdecl havok_sphere_type_create(s_havok_rounded_primitive_settings const &info);

#endif
