// @flags /O2 /GL-
// An existing physics world takes new gravity, solver settings and sleep intervals from a
// world description. Its broad phase bounds and collision settings stay in place.
#include <xmmintrin.h>
#include "layout_checks.h"

// The size checks cover the portions used here. These span the first 0x90 bytes of the
// description and the first 0x1b0 bytes of the world.
struct s_havok_world_settings_input
{
	__m128 gravity;
	char unknown10[0x34];
	float solver_error_scale;
	long solver_velocity_scale;
	long solver_iteration_count;
	char unknown50[0x38];
	long strict_sleep_check_time;
	long relaxed_sleep_check_time;
};

class c_havok_world_settings_writer
{
public:
	char unknown0[0x30];
	long strict_sleep_check_time;
	long relaxed_sleep_check_time;
	char unknown38[0xa8];
	__m128 gravity;
	char unknownf0[0x74];
	float solver_error_scale;
	long solver_velocity_scale;
	float solver_friction_scale;
	char unknown170[8];
	float solver_coupling_scale;
	long solver_iteration_count;
	float iteration_time_fraction;
	char unknown184[0x24];
	float contact_coupling_scale;
	float contact_iteration_fraction;

	void havok_world_apply_description(void const *record);
};

CHECK_OFFSET(s_havok_world_settings_input, gravity, 0);
CHECK_OFFSET(s_havok_world_settings_input, solver_error_scale, 0x44);
CHECK_OFFSET(s_havok_world_settings_input, solver_velocity_scale, 0x48);
CHECK_OFFSET(s_havok_world_settings_input, solver_iteration_count, 0x4c);
CHECK_OFFSET(s_havok_world_settings_input, strict_sleep_check_time, 0x88);
CHECK_OFFSET(s_havok_world_settings_input, relaxed_sleep_check_time, 0x8c);
CHECK_SIZE(s_havok_world_settings_input, 0x90);
CHECK_OFFSET(c_havok_world_settings_writer, strict_sleep_check_time, 0x30);
CHECK_OFFSET(c_havok_world_settings_writer, relaxed_sleep_check_time, 0x34);
CHECK_OFFSET(c_havok_world_settings_writer, gravity, 0xe0);
CHECK_OFFSET(c_havok_world_settings_writer, solver_error_scale, 0x164);
CHECK_OFFSET(c_havok_world_settings_writer, solver_velocity_scale, 0x168);
CHECK_OFFSET(c_havok_world_settings_writer, solver_friction_scale, 0x16c);
CHECK_OFFSET(c_havok_world_settings_writer, solver_coupling_scale, 0x178);
CHECK_OFFSET(c_havok_world_settings_writer, solver_iteration_count, 0x17c);
CHECK_OFFSET(c_havok_world_settings_writer, iteration_time_fraction, 0x180);
CHECK_OFFSET(c_havok_world_settings_writer, contact_coupling_scale, 0x1a8);
CHECK_OFFSET(c_havok_world_settings_writer, contact_iteration_fraction, 0x1ac);
CHECK_SIZE(c_havok_world_settings_writer, 0x1b0);

// Each solver iteration takes an equal fraction of the step. The iteration count must be nonzero.
// As in the world constructor, the friction scale is half the error scale.
// @retail 0x30c330
void c_havok_world_settings_writer::havok_world_apply_description(void const *record)
{
	s_havok_world_settings_input const *description = static_cast<s_havok_world_settings_input const *>(record);
	gravity = description->gravity;
	solver_error_scale = description->solver_error_scale;
	solver_velocity_scale = description->solver_velocity_scale;
	solver_friction_scale = description->solver_error_scale * 0.5f;
	solver_iteration_count = description->solver_iteration_count;
	// Both copies of the reciprocal precede the read of the coupling scale to match the original's code.
	*static_cast<float volatile *>(&contact_iteration_fraction) =
		iteration_time_fraction = 1.0f / (float)description->solver_iteration_count;
	contact_coupling_scale = *static_cast<float const volatile *>(&solver_coupling_scale);
	strict_sleep_check_time = description->strict_sleep_check_time;
	relaxed_sleep_check_time = description->relaxed_sleep_check_time;
}
