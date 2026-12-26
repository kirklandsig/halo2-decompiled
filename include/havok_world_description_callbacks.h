/* The Havok world descriptor uses these callbacks to read and apply simulation settings. */

#ifndef HAVOK_WORLD_DESCRIPTION_CALLBACKS_H
#define HAVOK_WORLD_DESCRIPTION_CALLBACKS_H

#include <xmmintrin.h>
#include "layout_checks.h"

struct s_havok_world_collision_input;
struct s_havok_world_settings_snapshot;

class c_havok_world_settings_reader
{
public:
	char unknown0[0x30];
	long strict_sleep_test_time;
	long relaxed_sleep_test_time;
	char unknown38[0x94];
	s_havok_world_collision_input *collision_input;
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

CHECK_OFFSET(c_havok_world_settings_reader, collision_input, 0xcc);

class c_havok_world_settings_writer;

/* The snapshot includes gravity, broad phase bounds, solver settings and collision options. It expresses
   the penetration increment as a fraction of the penetration limit, which must be nonzero.
   The destination's weld alignment limit stays unchanged. */
void __cdecl havok_world_export_settings(
	c_havok_world_settings_reader const *object, s_havok_world_settings_snapshot *out);

/* The world updates gravity, sleep test intervals and solver settings. It recalculates the step factors
   from a nonzero iteration count. Broad phase bounds and collision options stay unchanged. */
void __cdecl havok_world_apply_settings(c_havok_world_settings_writer *object, void const *record);

#endif
