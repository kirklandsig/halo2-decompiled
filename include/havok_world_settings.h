/* World settings give the solver its starting values and set the bounds of the broad phase,
   the search for bodies whose bounding boxes overlap. They also control when islands can sleep.
   An island is a group of bodies that wake and sleep together. */

#ifndef HAVOK_WORLD_SETTINGS_H
#define HAVOK_WORLD_SETTINGS_H

#include "layout_checks.h"

struct s_havok_world_vector
{
	float x;
	float y;
	float z;
	float w;

	// Sets x, y and z and clears w. The references to the second and fourth components
	// match the original's store order.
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

/* What a new physics world is built from. The constructor fills in the library's defaults.
   With uses_separate_islands each movable body starts in an island of its own, and the world splits islands
   whose bodies are no longer linked. Without it all movable bodies join the first active island.
   pair_capacity is the initial size, in pairs, of the lists of overlaps that begin or end.
   solver_error_scale is the share of an error that one solver iteration makes up for. solver_velocity_scale
   is the share of the bodies' velocity along a constraint row that one iteration takes away.
   A pair of bodies keeps its contact points between steps. It drops a point when the separation reaches
   contact_margin or the point has slid by contact_slide_limit. A new point within contact_merge_distance of a
   saved one updates that point if their normals nearly agree.
   can_cache_separation allows reuse of the gap between two shapes.
   A shape cast treats a gap of cast_tolerance or less as touching.
   The contact threshold test flags new contacts for rejection when their signed separation falls
   below the threshold. uses_threshold_listener controls whether the world registers the listener.
   The world multiplies penetration_limit by penetration_step_ratio to get the penetration increment.
   minimum_time_fraction is a fraction of a simulation step.
   The two sleep test times are the seconds between tests of an island. In a test every body votes on whether
   it can sleep. The island sleeps after six unanimous strict tests or one unanimous relaxed test.
   Contact welding discards contacts hidden by neighboring shapes. The convex welder compares the
   signed distance along a contact normal with weld_plane_tolerance and the dot product of two
   contact normals with weld_alignment_limit.
   Distances and times are floats here. havok_world_creation.cpp fills in the level's bounds as game vectors
   and havok_world_construction.cpp copies several of the floats as words, each through a view of its own. */
struct s_havok_world_settings
{
	s_havok_world_vector gravity_vector;
	s_havok_world_setting_flag uses_separate_islands;
	char unknown11[3];
	long pair_capacity;
	char unknown18[8];
	s_havok_world_vector bounds_minimum;
	s_havok_world_vector bounds_maximum;
	// The sweep reads an integer count. The constructor in havok_world_defaults.cpp
	// stores a floating-point zero here to match the original's code.
	float grid_subdivision_count;
	float solver_error_scale;
	float solver_velocity_scale;
	long solver_iteration_count;
	s_havok_world_setting_flag uses_contact_threshold;
	s_havok_world_setting_flag uses_threshold_listener;
	char unknown52[2];
	float penetration_limit;
	float penetration_step_ratio;
	float minimum_time_fraction;
	float contact_margin;
	s_havok_world_setting_flag can_cache_separation;
	char unknown65[3];
	float contact_merge_distance;
	float contact_slide_limit;
	float weld_plane_tolerance;
	float weld_alignment_limit;
	s_havok_world_setting_flag collision_step_flag; // Defaults to true. Construction and export copy it. Its purpose is unknown.
	char unknown79[3];
	float cast_tolerance;
	long cast_iteration_count;
	s_havok_world_setting_flag allows_island_sleep;
	char unknown85[3];
	float strict_sleep_test_time;
	float relaxed_sleep_test_time;

	s_havok_world_settings();
};

CHECK_OFFSET(s_havok_world_settings, bounds_minimum, 0x20);
CHECK_OFFSET(s_havok_world_settings, uses_threshold_listener, 0x51);
CHECK_OFFSET(s_havok_world_settings, strict_sleep_test_time, 0x88);
CHECK_SIZE(s_havok_world_settings, 0x90);

#endif
