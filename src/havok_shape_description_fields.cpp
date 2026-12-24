// @flags /O2 /GL-
// Havok (third-party physics library): copying an object's first value and
// its value at +0xc out, and a constructor clearing its second field.

struct s_havok_shape_description
{
	long field_0;

	s_havok_shape_description();
};

struct c_havok_shape_user_value
{
	char unknown0[8];
	long field_8;

	void havok_shape_get_user_value(long *value) const;
};

struct s_havok_rounded_shape_values
{
	long user_value;
	long radius;
};

class c_havok_rounded_shape_view
{
public:
	char field_0[0xc];
	long field_c;

	void havok_shape_export_common_fields(s_havok_rounded_shape_values *out) const;
};

// Copies the shape user value and the next field, such as a radius or child pointer, into a description.
// @retail 0x2fc4e0
void c_havok_rounded_shape_view::havok_shape_export_common_fields(s_havok_rounded_shape_values *out) const
{
	((c_havok_shape_user_value const *)this)->havok_shape_get_user_value(&out->user_value);
	out->radius = field_c;
}

struct s_havok_empty_shape_pair : s_havok_shape_description
{
	long wrapped_target;

	s_havok_empty_shape_pair();
};

// Initializes the extra field to zero after the base constructor clears the shape user value.
// @retail 0x2fc500
s_havok_empty_shape_pair::s_havok_empty_shape_pair()
{
	wrapped_target = 0;
}
