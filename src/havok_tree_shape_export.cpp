// @flags /O2 /GL-
// The tree shape type uses this callback to export the user value, child collection and tree code.
// Copying the description leaves both reference counts unchanged.

#include "havok_tree_shape_export.h"

struct s_havok_tree_shape_values;

class c_havok_tree_shape_source_view
{
public:
	void havok_tree_shape_get_description(s_havok_tree_shape_values *out) const;
};

// @retail 0x2fdfd0
void __cdecl havok_tree_type_get_description(c_havok_tree_shape_source_view const *object, s_havok_tree_shape_values *out)
{
	object->havok_tree_shape_get_description(out);
}
