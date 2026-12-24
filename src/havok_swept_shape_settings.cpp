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
	long user_value;
	char field_4[4];
	long field_8;
	float speed_threshold;
	float speed_reduction;
};

class c_havok_swept_shape
{
public:
	char field_0[0x20];
	float distance_squared;
	float distance;
	float second_distance;
	float shortfall_squared;

	void havok_swept_shape_set_settings(s_havok_sweep_settings const *arg_0);
};

// Sets the user value and the two distances, and works out the squares that queries need.
// @retail 0x2dbcf0
void c_havok_swept_shape::havok_swept_shape_set_settings(s_havok_sweep_settings const *arg_0)
{
	((c_havok_shape_user_value *)this)->havok_shape_set_user_value(&arg_0->user_value);
	distance = arg_0->speed_threshold;
	distance_squared = arg_0->speed_threshold * arg_0->speed_threshold;
	float second = arg_0->speed_reduction;
	second_distance = second;
	float gap = distance - second;
	shortfall_squared = gap * gap;
}
