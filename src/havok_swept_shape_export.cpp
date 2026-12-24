// @flags /O2 /GL-
// Havok (third-party physics library): copying an object's description out:
// the base's values, then three of its own fields.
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

struct s_havok_swept_shape_values : s_havok_rounded_shape_values
{
	long field_8;
	long field_c;
	long field_10;
};

class c_havok_swept_shape_values_view : public c_havok_rounded_shape_view
{
public:
	char field_10[0x14];
	long field_24;
	long field_28;
	char field_2c[4];
	long field_30;

	void havok_swept_shape_get_settings(s_havok_swept_shape_values *out) const;
};

// Copies the user value, radius, child and two distances of a swept shape out.
// @retail 0x2dbcc0
void c_havok_swept_shape_values_view::havok_swept_shape_get_settings(s_havok_swept_shape_values *out) const
{
	havok_shape_export_common_fields(out);
	out->field_8 = field_30;
	out->field_c = field_24;
	out->field_10 = field_28;
}
