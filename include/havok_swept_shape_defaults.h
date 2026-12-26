/* Default sweep settings leave the child for the caller to supply. */

#ifndef HAVOK_SWEPT_SHAPE_DEFAULTS_H
#define HAVOK_SWEPT_SHAPE_DEFAULTS_H

/* Sets the speed threshold to 20 and the speed reduction to 5 in caller-supplied storage. */
void __cdecl havok_sweep_settings_construct(void *memory);

#endif
