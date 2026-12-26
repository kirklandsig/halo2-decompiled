/* The swept shape type descriptor uses this callback to apply settings to an existing shape. */

#ifndef HAVOK_SWEPT_SHAPE_CONFIGURE_H
#define HAVOK_SWEPT_SHAPE_CONFIGURE_H

class c_havok_swept_shape;
struct s_havok_sweep_settings;

/* Replaces the user value and both speeds, recomputes the squared limits and keeps the child and radius. */
void __cdecl havok_swept_shape_apply_settings(
	c_havok_swept_shape *object, s_havok_sweep_settings const *description);

#endif
