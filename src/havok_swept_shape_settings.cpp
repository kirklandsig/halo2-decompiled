// @flags /O2 /GL-
// Applying sweep settings updates the user value and speed limits while keeping the child and its radius.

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

	void havok_swept_shape_set_settings(s_havok_sweep_settings const *settings);
};

// Store the squares of the full and reduced thresholds for comparisons with squared speed.
// @retail 0x2dbcf0
void c_havok_swept_shape::havok_swept_shape_set_settings(s_havok_sweep_settings const *settings)
{
	((c_havok_shape_user_value *)this)->havok_shape_set_user_value(&settings->user_value);
	distance = settings->speed_threshold;
	distance_squared = settings->speed_threshold * settings->speed_threshold;
	float second = settings->speed_reduction;
	second_distance = second;
	float gap = distance - second;
	shortfall_squared = gap * gap;
}
