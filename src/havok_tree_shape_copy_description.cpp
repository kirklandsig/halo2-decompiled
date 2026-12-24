// @flags /O2 /GL-
// Havok (third-party physics library): copying an object's description out:
// the base's values, then one field of its own.
struct s_havok_rounded_shape_values
{
	long field_0;
	long field_4;
};

class c_havok_rounded_shape_view
{
public:
	char field_0[0xc];
	long field_c;

	void havok_shape_export_common_fields(s_havok_rounded_shape_values *out) const;
};

struct s_havok_tree_shape_values : s_havok_rounded_shape_values
{
	long tree_code;
};

class c_havok_tree_shape_source_view : public c_havok_rounded_shape_view
{
public:
	long tree_code;

	void havok_tree_shape_get_description(s_havok_tree_shape_values *out) const;
};

// Copies the user value, child and tree of a tree shape into a description.
// @retail 0x2df5b0
void c_havok_tree_shape_source_view::havok_tree_shape_get_description(s_havok_tree_shape_values *out) const
{
	havok_shape_export_common_fields(out);
	out->tree_code = tree_code;
}
