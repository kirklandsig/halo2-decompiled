/* Copying out the description of the shape that wraps one other shape. */

#ifndef HAVOK_CHILD_WRAPPER_EXPORT_H
#define HAVOK_CHILD_WRAPPER_EXPORT_H

class c_havok_shape_export_view;
struct s_havok_shape_export_values;

/* Copies the user value and child pointer into the description without changing the child's
   reference count. The wrapper and rounded shapes share havok_shape_export_common_fields
   because the child pointer occupies the same word as a rounded shape's radius. */
void __cdecl havok_child_wrapper_export(
	c_havok_shape_export_view const *wrapper, s_havok_shape_export_values *description);

#endif
