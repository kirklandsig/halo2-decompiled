// @flags /O2 /GL-
// Applying sweep settings updates the user value and speed limits while keeping the child and its radius.

struct c_havok_shape_user_value
{
	char reference_header[8];
	long user_value;

	void havok_shape_set_user_value(long const *value);
};

struct s_havok_sweep_settings
{
	long user_value;
	char field_4[4];
	long child;
	float speed_threshold;
	float speed_reduction;
};

class c_havok_swept_shape
{
public:
	char field_0[0x20];
	float speed_threshold_squared;
	float speed_threshold;
	float speed_reduction;
	float reduced_speed_threshold_squared;

	void havok_swept_shape_set_settings(s_havok_sweep_settings const *settings);
};

// The swept pair agent compares squared speed with the full threshold squared.
// The shape also stores the square of the threshold minus the reduction.
// @retail 0x2dbcf0
void c_havok_swept_shape::havok_swept_shape_set_settings(s_havok_sweep_settings const *settings)
{
	((c_havok_shape_user_value *)this)->havok_shape_set_user_value(&settings->user_value);
	speed_threshold = settings->speed_threshold;
	speed_threshold_squared = settings->speed_threshold * settings->speed_threshold;
	float reduction = settings->speed_reduction;
	speed_reduction = reduction;
	float reduced_threshold = speed_threshold - reduction;
	reduced_speed_threshold_squared = reduced_threshold * reduced_threshold;
}
