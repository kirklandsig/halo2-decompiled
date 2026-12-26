// @flags /O2 /GL-
// A new Havok world description starts with gravity (0, -9.8, 0) and bounds from -500 to 500
// on each axis. The game overrides these defaults when it builds a world for the loaded BSP.

struct s_havok_world_vector
{
	float x;
	float y;
	float z;
	float w;

	// The references to the second and fourth components match the original's store order.
	void set(float x_value, float y_value, float z_value)
	{
		x = x_value;
		float &y_component = y;
		y_component = y_value;
		z = z_value;
		float &w_component = w;
		w_component = 0.0f;
	}
};

struct s_havok_world_setting_flag
{
	char value;

	s_havok_world_setting_flag() {}
	s_havok_world_setting_flag(bool value_) : value((char)value_) {}
};

// Defaults set distances and times as floats. The constructor in havok_world_construction.cpp
// copies several of them, including both sleep periods, as words.
struct s_havok_world_settings
{
	s_havok_world_vector gravity_vector;
	s_havok_world_setting_flag uses_separate_islands;
	char unknown11[3];
	long pair_capacity;
	char unknown18[8];
	s_havok_world_vector bounds_minimum;
	s_havok_world_vector bounds_maximum;
	// The sweep reads an integer count. The float store of zero below matches the original's code.
	float grid_subdivision_count;
	float solver_error_scale;
	float solver_velocity_scale;
	long solver_iteration_count;
	s_havok_world_setting_flag uses_contact_threshold;
	s_havok_world_setting_flag uses_threshold_listener;
	char unknown52[2];
	float penetration_limit;
	float penetration_step_ratio;
	float minimum_search_step_time;
	float contact_margin;
	s_havok_world_setting_flag can_cache_separation;
	char unknown65[3];
	float contact_merge_distance;
	float contact_slide_limit;
	float weld_plane_tolerance;
	float weld_alignment_limit;
	s_havok_world_setting_flag flag_78;
	char unknown79[3];
	float cast_tolerance;
	long cast_iteration_count;
	s_havok_world_setting_flag allows_island_sleep;
	char unknown85[3];
	float strict_sleep_test_time;
	float relaxed_sleep_test_time;

	s_havok_world_settings();
};

// By default, separate simulation islands can go to sleep independently.
// A subdivision count of zero makes the broad phase use a single cell along the X axis.
// @retail 0x3111d0
s_havok_world_settings::s_havok_world_settings()
{
	gravity_vector.set(0.0f, -9.8f, 0.0f);
	pair_capacity = 0x400;
	uses_separate_islands = true;
	bounds_minimum.set(-500.0f, -500.0f, -500.0f);
	bounds_maximum.set(500.0f, 500.0f, 500.0f);
	grid_subdivision_count = 0.0f;
	solver_error_scale = 0.6f;
	solver_velocity_scale = 1.0f;
	solver_iteration_count = 4;
	uses_contact_threshold = false;
	uses_threshold_listener = false;
	penetration_limit = -0.03f;
	penetration_step_ratio = 0.3f;
	minimum_search_step_time = 0.001f;
	contact_margin = 0.1f;
	can_cache_separation = true;
	contact_merge_distance = 0.05f;
	contact_slide_limit = 0.2f;
	weld_plane_tolerance = 0.01f;
	weld_alignment_limit = 0.999f;
	flag_78 = true;
	cast_tolerance = 0.01f;
	cast_iteration_count = 20;
	allows_island_sleep = true;
	// The two periods are in seconds. Each island tracks its own time between sleep tests.
	strict_sleep_test_time = 0.2f;
	relaxed_sleep_test_time = 10.0f;
}
