// @flags /O2 /GL-
// A tree shape's description lets the game recreate the shape with the same child collection
// and search tree.

#include "physlib_tree_shape_export.h"

struct s_physlib_tree_shape_values : s_physlib_shape_export_values
{
	long tree_code;
};

// Copies the user value, the child collection and the address of the search tree into the description.
// The common export copies the first two. The child occupies the field that holds the radius
// in a rounded shape.
// @retail 0x2df5b0
void c_physlib_tree_shape_source_view::physlib_tree_shape_get_description(s_physlib_tree_shape_values *out) const
{
	physlib_shape_export_common_fields(out);
	out->tree_code = tree_code;
}
