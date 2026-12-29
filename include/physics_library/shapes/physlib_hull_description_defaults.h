/* A new hull description starts with a zero user value, the shared convex radius
   (g_physlib_default_convex_radius) and empty vertex and plane arrays. */

#ifndef PHYSLIB_HULL_DESCRIPTION_DEFAULTS_H
#define PHYSLIB_HULL_DESCRIPTION_DEFAULTS_H

/* The defaults callback in g_physlib_convex_hull_callback_table constructs the description
   in 0x20 bytes supplied by the caller. */
void __cdecl physlib_hull_type_init_description(void *memory);

#endif
