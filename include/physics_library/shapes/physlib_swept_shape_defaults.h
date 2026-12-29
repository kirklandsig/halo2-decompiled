/* The swept shape type descriptor uses this callback to construct default sweep settings.
   The settings leave the child for the caller to supply. */

#ifndef PHYSLIB_SWEPT_SHAPE_DEFAULTS_H
#define PHYSLIB_SWEPT_SHAPE_DEFAULTS_H

/* Constructs the 20-byte description in memory with user value zero, the default convex radius
   and a null child. The speed threshold is 20 world units per second and the reduction is 5. */
void __cdecl physlib_sweep_settings_construct(void *memory);

#endif
