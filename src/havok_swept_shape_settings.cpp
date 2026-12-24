// @flags /O2 /GL-
// Havok (third-party physics library): setting an object from a
// description: its first value, a distance and its square, and a second
// distance with the square of how far it falls short of the first.

struct c_havok_shape_user_value
{
	char unknown0[8];
	long field_8;

	void havok_shape_set_user_value(long const *value);
};

struct s_havok_sweep_settings
{
	long field_0;
	char field_4[4];
	long field_8;
	float field_c;
	float field_10;
};

class c_havok_swept_shape
{
public:
	char field_0[0x20];
	float field_20;
	float field_24;
	float field_28;
	float field_2c;

	void havok_swept_shape_set_settings(s_havok_sweep_settings const *arg_0);
};

// Sets the user value and the two distances, and works out the squares that queries need.
// @retail 0x2dbcf0
void c_havok_swept_shape::havok_swept_shape_set_settings(s_havok_sweep_settings const *arg_0)
{
	((c_havok_shape_user_value *)this)->havok_shape_set_user_value(&arg_0->field_0);
	field_24 = arg_0->field_c;
	field_20 = arg_0->field_c * arg_0->field_c;
	float second = arg_0->field_10;
	field_28 = second;
	float gap = field_24 - second;
	field_2c = gap * gap;
}
