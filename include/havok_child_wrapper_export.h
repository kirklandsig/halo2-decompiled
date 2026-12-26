/* Copying out the description of the shape that wraps one other shape. */

#ifndef HAVOK_CHILD_WRAPPER_EXPORT_H
#define HAVOK_CHILD_WRAPPER_EXPORT_H

class c_havok_rounded_shape_view;
struct s_havok_rounded_shape_values;

/* The wrapper stores its child pointer where a rounded shape stores its radius. The shared copy
   reads the user value and that pointer without changing the child's reference count. */
void __cdecl havok_child_wrapper_export(
	c_havok_rounded_shape_view const *wrapper, s_havok_rounded_shape_values *description);

#endif
