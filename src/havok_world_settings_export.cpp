// @flags /O2 /GL-
// A world description collects gravity, broad phase bounds, solver settings and sleep intervals
// from the running world. Its contact and cast settings come from the world's collision input.
// The long fields used to copy floating-point settings preserve their bits without conversion.
#include <xmmintrin.h>

struct s_havok_world_step_options
{
	char can_cache_separation;
	char unknown1[3];
	long contact_merge_distance;
	long contact_slide_limit;
	long weld_plane_tolerance;
	long field_10;
	char flag_14;
	char unknown15[3];
	long linear_cast_tolerance;
	long linear_cast_iteration_count;
};

struct s_havok_world_collision_input
{
	long field_0;
	long field_4;
	long collision_tolerance;
	s_havok_world_step_options *detail;
};

struct s_havok_world_settings_snapshot
{
	__m128 gravity;
	char uses_separate_islands;
	char unknown11[3];
	long pair_buffer_capacity;
	char unknown18[8];
	__m128 broadphase_minimum;
	__m128 broadphase_maximum;
	long sweep_division_count;
	long solver_error_scale;
	long solver_velocity_scale;
	long solver_iteration_count;
	char uses_contact_threshold;
	char uses_threshold_listener;
	char unknown52[2];
	float penetration_limit;
	float penetration_increment_ratio;
	long minimum_search_step;
	long collision_tolerance;
	char can_cache_separation;
	char unknown65[3];
	long contact_merge_distance;
	long contact_slide_limit;
	long weld_plane_tolerance;
	// Export leaves the description's weld alignment limit unchanged.
	char unknown74[4];
	char flag_78;
	char unknown79[3];
	long linear_cast_tolerance;
	long linear_cast_iteration_count;
	char can_deactivate_islands;
	char unknown85[3];
	long strict_sleep_check_time;
	long relaxed_sleep_check_time;
};

class c_havok_world_settings_reader
{
public:
	char unknown0[0x30];
	long strict_sleep_check_time;
	long relaxed_sleep_check_time;
	char unknown38[0x94];
	s_havok_world_collision_input *link;
	char unknownd0[0x10];
	__m128 gravity;
	char unknownf0[0x74];
	long solver_error_scale;
	long solver_velocity_scale;
	char unknown16c[0x10];
	long solver_iteration_count;
	char unknown180[0x90];
	__m128 broadphase_minimum;
	__m128 broadphase_maximum;
	long sweep_division_count;
	long pair_buffer_capacity;
	char unknown238[4];
	char uses_separate_islands;
	char can_deactivate_islands;
	char uses_contact_threshold;
	char uses_threshold_listener;
	char unknown240[4];
	float penetration_limit;
	float penetration_increment;
	long minimum_search_step;

	void havok_world_get_description(s_havok_world_settings_snapshot *out) const;
};

// The description stores the penetration increment as a fraction of the limit. The world
// constructor multiplies the two to recover the increment.
// @retail 0x30c200
void c_havok_world_settings_reader::havok_world_get_description(s_havok_world_settings_snapshot *out) const
{
	out->gravity = gravity;
	out->uses_separate_islands = uses_separate_islands;
	out->broadphase_minimum = broadphase_minimum;
	out->broadphase_maximum = broadphase_maximum;
	out->pair_buffer_capacity = pair_buffer_capacity;
	out->sweep_division_count = sweep_division_count;
	out->solver_error_scale = solver_error_scale;
	out->solver_velocity_scale = solver_velocity_scale;
	out->solver_iteration_count = solver_iteration_count;
	out->collision_tolerance = link->collision_tolerance;
	out->contact_merge_distance = link->detail->contact_merge_distance;
	out->contact_slide_limit = link->detail->contact_slide_limit;
	out->weld_plane_tolerance = link->detail->weld_plane_tolerance;

	out->can_cache_separation = link->detail->can_cache_separation;
	out->flag_78 = link->detail->flag_14;
	out->linear_cast_tolerance = link->detail->linear_cast_tolerance;
	out->linear_cast_iteration_count = link->detail->linear_cast_iteration_count;
	out->uses_contact_threshold = uses_contact_threshold;
	// Export the registration option at 0x23f. The current registration state is at 0x240.
	out->uses_threshold_listener = uses_threshold_listener;
	out->penetration_limit = penetration_limit;
	out->penetration_increment_ratio = penetration_increment / penetration_limit;
	// The contact search measures time in fractions of a step. The sleep intervals are in seconds.
	out->minimum_search_step = minimum_search_step;
	out->can_deactivate_islands = can_deactivate_islands;
	out->strict_sleep_check_time = strict_sleep_check_time;
	out->relaxed_sleep_check_time = relaxed_sleep_check_time;
}
