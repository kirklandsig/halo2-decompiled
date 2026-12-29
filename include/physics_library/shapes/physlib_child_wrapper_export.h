/* Copying out the description of the shape that wraps one other shape. */

#ifndef PHYSLIB_CHILD_WRAPPER_EXPORT_H
#define PHYSLIB_CHILD_WRAPPER_EXPORT_H

class c_physlib_shape_export_view;
struct s_physlib_shape_export_values;

/* Copies the user value and child pointer into the description without changing the child's
   reference count. The wrapper and rounded shapes share physlib_shape_export_common_fields
   because the child pointer occupies the same word as a rounded shape's radius. */
void __cdecl physlib_child_wrapper_export(
	c_physlib_shape_export_view const *wrapper, s_physlib_shape_export_values *description);

#endif
