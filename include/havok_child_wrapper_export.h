/* Copying out the description of the shape that wraps one other shape. */

#ifndef HAVOK_CHILD_WRAPPER_EXPORT_H
#define HAVOK_CHILD_WRAPPER_EXPORT_H

class c_havok_rounded_shape_view;
struct s_havok_rounded_shape_values;

/* Copies the user value and the pointer to the child. The child's reference count stays as it is. */
void __cdecl havok_child_wrapper_export(
	c_havok_rounded_shape_view const *wrapper, s_havok_rounded_shape_values *description);

#endif
