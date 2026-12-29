// @flags /O2 /GL-
// The description of a new physics world starts with gravity (0, -9.8, 0) and bounds from -500 to
// 500 on each axis. The game overrides these defaults when it builds a world for the loaded BSP.

#include "physlib_world_settings.h"

// Distances are in meters. See s_physlib_world_settings in physlib_world_settings.h for the field meanings.
// Separate simulation islands can go to sleep independently. A subdivision count of zero makes
// the broad phase, the search for bodies whose bounding boxes overlap, use a single cell along the X axis.
// @retail 0x3111d0
s_physlib_world_settings::s_physlib_world_settings()
{
	gravity_vector.set(0.0f, -9.8f, 0.0f);
	pair_capacity = 0x400;
	uses_separate_islands = true;
	bounds_minimum.set(-500.0f, -500.0f, -500.0f);
	bounds_maximum.set(500.0f, 500.0f, 500.0f);
	// The sweep reads an integer count. The floating-point zero matches the original's code.
	grid_subdivision_count = 0.0f;
	solver_error_scale = 0.6f;
	solver_velocity_scale = 1.0f;
	solver_iteration_count = 4;
	uses_contact_threshold = false;
	uses_threshold_listener = false;
	penetration_limit = -0.03f;
	penetration_step_ratio = 0.3f;
	minimum_time_fraction = 0.001f; // A fraction of the simulation step, not seconds.
	contact_margin = 0.1f;
	can_cache_separation = true;
	contact_merge_distance = 0.05f;
	contact_slide_limit = 0.2f;
	weld_plane_tolerance = 0.01f;
	weld_alignment_limit = 0.999f;
	collision_step_flag = true;
	cast_tolerance = 0.01f;
	cast_iteration_count = 20;
	allows_island_sleep = true;
	// The two periods are in seconds. Each island tracks its own time between sleep tests.
	strict_sleep_test_time = 0.2f;
	relaxed_sleep_test_time = 10.0f;
}
