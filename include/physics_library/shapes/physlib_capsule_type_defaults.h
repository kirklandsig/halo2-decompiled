/* Default description of a capsule. */

#ifndef PHYSLIB_CAPSULE_TYPE_DEFAULTS_H
#define PHYSLIB_CAPSULE_TYPE_DEFAULTS_H

/* Constructs a 0x30-byte capsule description in memory, with the user value 0, the default radius
   (g_physlib_default_convex_radius) and a segment from the origin to (1, 0, 0). */
void __cdecl physlib_capsule_type_init_description(void *memory);

#endif
