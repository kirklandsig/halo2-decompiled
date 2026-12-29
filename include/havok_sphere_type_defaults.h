/* A new sphere description starts with a zero user value and the default convex radius
   (g_havok_default_convex_radius, initially 0.05). */

#ifndef HAVOK_SPHERE_TYPE_DEFAULTS_H
#define HAVOK_SPHERE_TYPE_DEFAULTS_H

/* Constructs the eight-byte s_havok_radius_description (havok_shape_descriptions.h)
   in the caller's storage. */
void __cdecl havok_sphere_type_init_description(void *memory);

#endif
