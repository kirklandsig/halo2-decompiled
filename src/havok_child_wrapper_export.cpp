// @flags /O2 /GL-
// Havok (third-party physics library): copying an object's description out,
// as a free function.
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

// Writes the user value and child reference to the description of a wrapped shape.
// @retail 0x2fbfd0
void __cdecl havok_child_wrapper_export(c_havok_rounded_shape_view const *object, s_havok_rounded_shape_values *out)
{
	object->havok_shape_export_common_fields(out);
}
