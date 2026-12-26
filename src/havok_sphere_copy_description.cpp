// @flags /O2 /GL-
// The two words of a sphere description hold the user value and the radius, in that order.
// The common exporter copies the radius bits unchanged.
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

class c_havok_sphere_source_view : public c_havok_rounded_shape_view
{
public:
	void havok_sphere_get_description(s_havok_rounded_shape_values *out) const;
};

// @retail 0x2decc0
void c_havok_sphere_source_view::havok_sphere_get_description(s_havok_rounded_shape_values *out) const
{
	havok_shape_export_common_fields(out);
}
