// @flags /O2 /GL-
// An existing physics world takes new gravity, solver settings and sleep intervals from a
// world description. Its broad phase bounds and collision settings stay in place.
#include <xmmintrin.h>
#include <stddef.h>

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
	float contact_friction_scale;

	void havok_world_apply_description(void const *record);
};

typedef char assert_record_vector_0[(offsetof(s_havok_world_settings_input, gravity) == 0) ? 1 : -1];
typedef char assert_record_field_44[(offsetof(s_havok_world_settings_input, solver_error_scale) == 0x44) ? 1 : -1];
typedef char assert_record_field_48[(offsetof(s_havok_world_settings_input, solver_velocity_scale) == 0x48) ? 1 : -1];
typedef char assert_record_count_4c[(offsetof(s_havok_world_settings_input, solver_iteration_count) == 0x4c) ? 1 : -1];
typedef char assert_record_field_88[(offsetof(s_havok_world_settings_input, strict_sleep_check_time) == 0x88) ? 1 : -1];
typedef char assert_record_field_8c[(offsetof(s_havok_world_settings_input, relaxed_sleep_check_time) == 0x8c) ? 1 : -1];
typedef char assert_record_size[(sizeof(s_havok_world_settings_input) == 0x90) ? 1 : -1];
typedef char assert_object_field_30[(offsetof(c_havok_world_settings_writer, strict_sleep_check_time) == 0x30) ? 1 : -1];
typedef char assert_object_field_34[(offsetof(c_havok_world_settings_writer, relaxed_sleep_check_time) == 0x34) ? 1 : -1];
typedef char assert_object_vector_e0[(offsetof(c_havok_world_settings_writer, gravity) == 0xe0) ? 1 : -1];
typedef char assert_object_field_164[(offsetof(c_havok_world_settings_writer, solver_error_scale) == 0x164) ? 1 : -1];
typedef char assert_object_field_168[(offsetof(c_havok_world_settings_writer, solver_velocity_scale) == 0x168) ? 1 : -1];
typedef char assert_object_half_16c[(offsetof(c_havok_world_settings_writer, solver_friction_scale) == 0x16c) ? 1 : -1];
typedef char assert_object_field_178[(offsetof(c_havok_world_settings_writer, solver_coupling_scale) == 0x178) ? 1 : -1];
typedef char assert_object_count_17c[(offsetof(c_havok_world_settings_writer, solver_iteration_count) == 0x17c) ? 1 : -1];
typedef char assert_object_reciprocal_180[(offsetof(c_havok_world_settings_writer, iteration_time_fraction) == 0x180) ? 1 : -1];
typedef char assert_object_field_1a8[(offsetof(c_havok_world_settings_writer, contact_coupling_scale) == 0x1a8) ? 1 : -1];
typedef char assert_object_reciprocal_1ac[(offsetof(c_havok_world_settings_writer, contact_friction_scale) == 0x1ac) ? 1 : -1];
typedef char assert_object_size[(sizeof(c_havok_world_settings_writer) == 0x1b0) ? 1 : -1];

// Each solver iteration takes an equal fraction of the step. The iteration count must be nonzero.
// As in the world constructor, the friction scale is half the error scale.
// @retail 0x30c330
void c_havok_world_settings_writer::havok_world_apply_description(void const *record)
{
	s_havok_world_settings_input const *state = static_cast<s_havok_world_settings_input const *>(record);
	gravity = state->gravity;
	solver_error_scale = state->solver_error_scale;
	solver_velocity_scale = state->solver_velocity_scale;
	solver_friction_scale = state->solver_error_scale * 0.5f;
	solver_iteration_count = state->solver_iteration_count;
	// Both copies of the reciprocal precede the read of the coupling scale to match the original's code.
	*static_cast<float volatile *>(&contact_friction_scale) =
		iteration_time_fraction = 1.0f / (float)state->solver_iteration_count;
	contact_coupling_scale = *static_cast<float const volatile *>(&solver_coupling_scale);
	strict_sleep_check_time = state->strict_sleep_check_time;
	relaxed_sleep_check_time = state->relaxed_sleep_check_time;
}
