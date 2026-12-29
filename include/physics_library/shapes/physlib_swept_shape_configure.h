/* The swept shape type descriptor uses this callback to apply settings to an existing shape. */

#ifndef PHYSLIB_SWEPT_SHAPE_CONFIGURE_H
#define PHYSLIB_SWEPT_SHAPE_CONFIGURE_H

class c_physlib_swept_shape;
struct s_physlib_sweep_settings;

/* Replaces the user value and both speeds, recomputes the squared limits and keeps the child and radius. */
void __cdecl physlib_swept_shape_apply_settings(
	c_physlib_swept_shape *object, s_physlib_sweep_settings const *description);

#endif
