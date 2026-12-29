/* A new sphere description starts with a zero user value and the default convex radius
   (g_physlib_default_convex_radius, initially 0.05). */

#ifndef PHYSLIB_SPHERE_TYPE_DEFAULTS_H
#define PHYSLIB_SPHERE_TYPE_DEFAULTS_H

/* Constructs the eight-byte s_physlib_radius_description (physlib_shape_descriptions.h)
   in the caller's storage. */
void __cdecl physlib_sphere_type_init_description(void *memory);

#endif
