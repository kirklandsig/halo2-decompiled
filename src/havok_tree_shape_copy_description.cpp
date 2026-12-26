// @flags /O2 /GL-
// A tree shape's description lets the game recreate the shape with the same child collection
// and search tree.

#include "havok_shape_export.h"

struct s_havok_tree_shape_values : s_havok_shape_export_values
{
	long tree_code;
};

class c_havok_tree_shape_source_view : public c_havok_shape_export_view
{
public:
	long tree_code;

	void havok_tree_shape_get_description(s_havok_tree_shape_values *out) const;
};

// The common export copies the user value and the child reference. The child occupies the field
// that holds the radius in a rounded shape.
// @retail 0x2df5b0
void c_havok_tree_shape_source_view::havok_tree_shape_get_description(s_havok_tree_shape_values *out) const
{
	havok_shape_export_common_fields(out);
	out->tree_code = tree_code;
}
