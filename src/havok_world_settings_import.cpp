// @flags /O2 /GL-
// Havok (third-party physics library): apply the fields of a flat state record.
#include <xmmintrin.h>
#include <stddef.h>

// Local views through the accessed extent; unknown ranges omit other fields.
// The 0x90 record and 0x1b0 object assertions describe modelled prefixes,
// not proven allocation sizes.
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

// Copy the record, halve its float at +0x44, and cache the reciprocal count.
// @retail 0x30c330
void c_havok_world_settings_writer::havok_world_apply_description(void const *record)
{
	s_havok_world_settings_input const *state = static_cast<s_havok_world_settings_input const *>(record);
	gravity = state->gravity;
	solver_error_scale = state->solver_error_scale;
	solver_velocity_scale = state->solver_velocity_scale;
	solver_friction_scale = state->solver_error_scale * 0.5f;
	solver_iteration_count = state->solver_iteration_count;
	// Retail finishes both reciprocal stores before reading the current value.
	*static_cast<float volatile *>(&contact_friction_scale) =
		iteration_time_fraction = 1.0f / (float)state->solver_iteration_count;
	// Pair this ordered read with the preceding cache store.
	contact_coupling_scale = *static_cast<float const volatile *>(&solver_coupling_scale);
	strict_sleep_check_time = state->strict_sleep_check_time;
	relaxed_sleep_check_time = state->relaxed_sleep_check_time;
}
