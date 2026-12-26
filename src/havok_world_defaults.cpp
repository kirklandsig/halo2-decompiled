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

struct s_havok_world_settings
{
	s_havok_world_vector gravity;
	s_havok_world_setting_flag defaults_to_separate_islands;
	char unknown11[3];
	long pair_capacity;
	char unknown18[8];
	s_havok_world_vector lower;
	s_havok_world_vector upper;
	float grid_subdivision_count;
	float solver_error_scale;
	float solver_velocity_scale;
	long solver_iteration_count;
	s_havok_world_setting_flag defaults_to_threshold_testing;
	s_havok_world_setting_flag subscribes_listener_by_default;
	char unknown52[2];
	float penetration_limit;
	float penetration_step_ratio;
	float minimum_search_step_time;
	float contact_margin;
	s_havok_world_setting_flag caches_separation_by_default;
	char unknown65[3];
	float contact_merge_distance;
	float contact_slide_limit;
	float weld_plane_tolerance;
	float weld_alignment_limit;
	s_havok_world_setting_flag flag_78;
	char unknown79[3];
	float cast_tolerance;
	long cast_iteration_count;
	s_havok_world_setting_flag allows_sleep_by_default;
	char unknown85[3];
	float strict_sleep_check_time;
	float relaxed_sleep_check_time;

	s_havok_world_settings();
};

// By default, separate simulation islands can go to sleep independently.
// A subdivision count of zero makes the broad phase use a single cell along the X axis.
// @retail 0x3111d0
s_havok_world_settings::s_havok_world_settings()
{
	gravity.set(0.0f, -9.8f, 0.0f);
	pair_capacity = 0x400;
	defaults_to_separate_islands = true;
	lower.set(-500.0f, -500.0f, -500.0f);
	upper.set(500.0f, 500.0f, 500.0f);
	grid_subdivision_count = 0.0f;
	solver_error_scale = 0.6f;
	solver_velocity_scale = 1.0f;
	solver_iteration_count = 4;
	defaults_to_threshold_testing = false;
	subscribes_listener_by_default = false;
	penetration_limit = -0.03f;
	penetration_step_ratio = 0.3f;
	minimum_search_step_time = 0.001f;
	contact_margin = 0.1f;
	caches_separation_by_default = true;
	contact_merge_distance = 0.05f;
	contact_slide_limit = 0.2f;
	weld_plane_tolerance = 0.01f;
	weld_alignment_limit = 0.999f;
	flag_78 = true;
	cast_tolerance = 0.01f;
	cast_iteration_count = 20;
	allows_sleep_by_default = true;
	// The two periods are in seconds. Each island tracks its own time between sleep tests.
	strict_sleep_check_time = 0.2f;
	relaxed_sleep_check_time = 10.0f;
}
