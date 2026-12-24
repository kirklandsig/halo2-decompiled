// @flags /O2 /GL-
// Havok (third-party physics library): copying an object's description out,
// as a free function.

struct s_havok_tree_shape_values;

class c_havok_tree_shape_source_view
{
public:
	void havok_tree_shape_get_description(s_havok_tree_shape_values *out) const;
};

// Copies the user value, child collection and tree reference into the tree shape description.
// @retail 0x2fdfd0
void __cdecl havok_tree_type_get_description(c_havok_tree_shape_source_view const *object, s_havok_tree_shape_values *out)
{
	object->havok_tree_shape_get_description(out);
}
