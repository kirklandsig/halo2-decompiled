/* Default description of a capsule. */

#ifndef HAVOK_CAPSULE_TYPE_DEFAULTS_H
#define HAVOK_CAPSULE_TYPE_DEFAULTS_H

/* Constructs a capsule description in the memory given, with the user value 0, the default radius
   (g_havok_default_convex_radius) and a segment from the origin to (1, 0, 0). */
void __cdecl havok_capsule_type_init_description(void *memory);

#endif
