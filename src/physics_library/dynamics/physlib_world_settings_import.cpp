// @flags /O2 /GL-
// An existing physics world takes new gravity, solver settings and sleep intervals from a
// world description. Its collision settings and the bounds of the broad phase, the rough search
// for overlapping bounding boxes, stay in place.
#include "physlib_world_description_callbacks.h"

/* The world description as this file reads it. It has the layout of s_physlib_world_settings in
   physlib_world_settings.h. unknown10 and unknown50 cover the settings that the import leaves out.
   The solver velocity scale and both sleep test times are floats there. They are declared long here
   because the import copies their bits without conversion. */
struct s_physlib_world_settings_input
{
	__m128 gravity;
	char unknown10[0x34];
	float solver_error_scale;
	long solver_velocity_scale;
	long solver_iteration_count;
	char unknown50[0x38];
	long strict_sleep_test_time;
	long relaxed_sleep_test_time;
};

CHECK_OFFSET(s_physlib_world_settings_input, gravity, 0);
CHECK_OFFSET(s_physlib_world_settings_input, solver_error_scale, 0x44);
CHECK_OFFSET(s_physlib_world_settings_input, solver_velocity_scale, 0x48);
CHECK_OFFSET(s_physlib_world_settings_input, solver_iteration_count, 0x4c);
CHECK_OFFSET(s_physlib_world_settings_input, strict_sleep_test_time, 0x88);
CHECK_OFFSET(s_physlib_world_settings_input, relaxed_sleep_test_time, 0x8c);
CHECK_SIZE(s_physlib_world_settings_input, 0x90);

// Copies the settings from the description into the world and calculates the values that depend on them.
// Each solver iteration takes an equal fraction of the step. The iteration count must be nonzero.
// As in the world constructor, the friction scale is half the error scale.
// s_physlib_solver_step in physlib_solver_dispatch.h says what the solver uses each scale for.
// @retail 0x30c330
void c_physlib_world_settings_writer::physlib_world_apply_description(void const *description)
{
	s_physlib_world_settings_input const *settings = static_cast<s_physlib_world_settings_input const *>(description);
	gravity = settings->gravity;
	solver_error_scale = settings->solver_error_scale;
	solver_velocity_scale = settings->solver_velocity_scale;
	solver_friction_scale = settings->solver_error_scale * 0.5f;
	solver_iteration_count = settings->solver_iteration_count;
	// Both copies of the reciprocal precede the read of the coupling scale to match the original's code.
	*static_cast<float volatile *>(&contact_iteration_fraction) =
		iteration_time_fraction = 1.0f / (float)settings->solver_iteration_count;
	contact_coupling_scale = *static_cast<float const volatile *>(&solver_coupling_scale);
	strict_sleep_test_time = settings->strict_sleep_test_time;
	relaxed_sleep_test_time = settings->relaxed_sleep_test_time;
}
