// @flags /O2 /GL-
// A world description collects gravity, solver settings, sleep intervals and the bounds of the
// broad phase, the rough search for overlapping bounding boxes, from the running world. Islands
// are groups of bodies that wake and sleep together. Contact and cast settings come from the
// world's collision input. The long fields used to copy floating-point settings preserve their
// bits without conversion.
#include "physlib_world_description_callbacks.h"

// The settings for contacts and casts, as s_physlib_collision_step_settings in physlib_world_construction.cpp.
struct s_physlib_world_step_options
{
	char can_cache_separation;
	char unknown1[3];
	long contact_merge_distance;
	long contact_slide_limit;
	long weld_plane_tolerance;
	long weld_alignment_limit;
	char collision_step_flag;
	char unknown15[3];
	long linear_cast_tolerance;
	long linear_cast_iteration_count;
};

// The fields of s_physlib_collision_input_fields in physlib_world.h. The margin is a float, copied as a word.
struct s_physlib_world_collision_input
{
	long dispatcher;
	long filter;
	long contact_margin;
	s_physlib_world_step_options *step_settings;
};

// The same record as s_physlib_world_settings in physlib_world_settings.h, as the export writes it.
// Export copies scalar floats as words except for the two penetration terms.
struct s_physlib_world_settings_snapshot
{
	__m128 gravity_vector;
	char uses_separate_islands;
	char unknown11[3];
	long pair_capacity;
	char unknown18[8];
	__m128 bounds_minimum;
	__m128 bounds_maximum;
	long grid_subdivision_count;
	long solver_error_scale;
	long solver_velocity_scale;
	long solver_iteration_count;
	char uses_contact_threshold;
	char uses_threshold_listener;
	char unknown52[2];
	float penetration_limit;
	float penetration_step_ratio;
	long minimum_time_fraction;
	long contact_margin;
	char can_cache_separation;
	char unknown65[3];
	long contact_merge_distance;
	long contact_slide_limit;
	long weld_plane_tolerance;
	// Export leaves the description's weld alignment limit unchanged.
	long weld_alignment_limit;
	char collision_step_flag;
	char unknown79[3];
	long cast_tolerance;
	long cast_iteration_count;
	char allows_island_sleep;
	char unknown85[3];
	long strict_sleep_test_time;
	long relaxed_sleep_test_time;
};

// Copies the running world's simulation settings into a description. It stores the penetration
// increment as a fraction of the nonzero limit. The world constructor multiplies the two
// to recover the increment.
// @retail 0x30c200
void c_physlib_world_settings_reader::physlib_world_get_description(s_physlib_world_settings_snapshot *out) const
{
	out->gravity_vector = gravity;
	out->uses_separate_islands = uses_separate_islands;
	out->bounds_minimum = broadphase_minimum;
	out->bounds_maximum = broadphase_maximum;
	out->pair_capacity = pair_buffer_capacity;
	out->grid_subdivision_count = sweep_division_count;
	out->solver_error_scale = solver_error_scale;
	out->solver_velocity_scale = solver_velocity_scale;
	out->solver_iteration_count = solver_iteration_count;
	out->contact_margin = collision_input->contact_margin;
	out->contact_merge_distance = collision_input->step_settings->contact_merge_distance;
	out->contact_slide_limit = collision_input->step_settings->contact_slide_limit;
	out->weld_plane_tolerance = collision_input->step_settings->weld_plane_tolerance;

	out->can_cache_separation = collision_input->step_settings->can_cache_separation;
	out->collision_step_flag = collision_input->step_settings->collision_step_flag;
	out->cast_tolerance = collision_input->step_settings->linear_cast_tolerance;
	out->cast_iteration_count = collision_input->step_settings->linear_cast_iteration_count;
	out->uses_contact_threshold = uses_contact_threshold;
	// The threshold listener flags new contacts for rejection if their signed separation is below a limit.
	// The option at 0x23f controls whether the world registers the listener. The world leaves it
	// uninitialized until it first enables the test.
	// c_physlib_world::is_listener_registered at 0x240 gives the current registration state.
	out->uses_threshold_listener = uses_threshold_listener;
	out->penetration_limit = penetration_limit;
	out->penetration_step_ratio = penetration_increment / penetration_limit;
	// The contact search measures time in fractions of a step. The sleep intervals are in seconds.
	out->minimum_time_fraction = minimum_search_step;
	out->allows_island_sleep = can_deactivate_islands;
	out->strict_sleep_test_time = strict_sleep_test_time;
	out->relaxed_sleep_test_time = relaxed_sleep_test_time;
}
