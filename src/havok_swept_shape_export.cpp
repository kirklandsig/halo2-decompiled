// @flags /O2 /GL-
// The swept shape description includes the user value and radius from the base shape,
// the child shape, the speed threshold and the speed reduction.
// The long fields in this view copy the floating-point values bit for bit.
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
	long child;
	long speed_threshold;
	long speed_reduction;
};

class c_havok_swept_shape_values_view : public c_havok_rounded_shape_view
{
public:
	char field_10[0x14];
	long speed_threshold;
	long speed_reduction;
	char reduced_speed_threshold_squared[4];
	long child;

	void havok_swept_shape_get_settings(s_havok_swept_shape_values *out) const;
};

// @retail 0x2dbcc0
void c_havok_swept_shape_values_view::havok_swept_shape_get_settings(s_havok_swept_shape_values *out) const
{
	havok_shape_export_common_fields(out);
	out->child = child;
	out->speed_threshold = speed_threshold;
	out->speed_reduction = speed_reduction;
}
