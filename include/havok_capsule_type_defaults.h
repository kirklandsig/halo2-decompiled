/* Default description of a capsule, and copying the description of a sphere out. */

#ifndef HAVOK_CAPSULE_TYPE_DEFAULTS_H
#define HAVOK_CAPSULE_TYPE_DEFAULTS_H

class c_havok_sphere_source_view;
struct s_havok_rounded_shape_values;

/* Constructs a capsule description in the memory given, with the user value 0, the default radius
   (g_havok_default_convex_radius) and a segment from the origin to (1, 0, 0). */
void __cdecl havok_capsule_type_init_description(void *memory);

/* Copies the user value and the radius of a sphere into a description. */
void __cdecl havok_sphere_type_get_description(
	c_havok_sphere_source_view const *object, s_havok_rounded_shape_values *out);

#endif
