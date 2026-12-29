// @flags /O2 /GL-
// The tree shape type uses this callback to export the user value, child collection and search tree.
// Copying the description leaves both reference counts unchanged.

#include "physlib_tree_shape_export.h"

// @retail 0x2fdfd0
void __cdecl physlib_tree_type_get_description(c_physlib_tree_shape_source_view const *object, s_physlib_tree_shape_values *out)
{
	object->physlib_tree_shape_get_description(out);
}
