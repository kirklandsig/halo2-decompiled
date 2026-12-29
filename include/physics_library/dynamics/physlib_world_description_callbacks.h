/* These callbacks read the settings of a physics world and apply new ones. They belong to the world's type descriptor,
   the record that the physics library uses to create objects from descriptions and write them back.
   The two classes are views of the world, c_physlib_world in physlib_world.h, with the fields that the export
   reads and those that the import writes. */

#ifndef PHYSLIB_WORLD_DESCRIPTION_CALLBACKS_H
#define PHYSLIB_WORLD_DESCRIPTION_CALLBACKS_H

#include <xmmintrin.h>
#include "layout_checks.h"

struct s_physlib_world_collision_input;
struct s_physlib_world_settings_snapshot;

/* The world as the export of its settings reads it. The solver scales, the sleep test times and
   minimum_search_step hold floats, which the export copies as words to keep their bits.
   minimum_search_step is the world's minimum_time_fraction. The contact time search stops
   halving an interval when its half is at most this fraction of the simulation step. */
class c_physlib_world_settings_reader
{
public:
	char unknown0[0x30];
	long strict_sleep_test_time;
	long relaxed_sleep_test_time;
	char unknown38[0x94];
	s_physlib_world_collision_input *collision_input;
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

	void physlib_world_get_description(s_physlib_world_settings_snapshot *out) const;
};

CHECK_OFFSET(c_physlib_world_settings_reader, collision_input, 0xcc);

/* The world as the import of new settings writes it. All the fields it changes lie in the first 0x1b0 bytes.
   The solver error scale is a float here because the friction scale is calculated from it. The solver
   velocity scale and the sleep test times hold floats too, but the import only copies their bits. */
class c_physlib_world_settings_writer
{
public:
	char unknown0[0x30];
	long strict_sleep_test_time;
	long relaxed_sleep_test_time;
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

	/* The description has the layout of s_physlib_world_settings in physlib_world_settings.h. */
	void physlib_world_apply_description(void const *description);
};

CHECK_OFFSET(c_physlib_world_settings_writer, strict_sleep_test_time, 0x30);
CHECK_OFFSET(c_physlib_world_settings_writer, relaxed_sleep_test_time, 0x34);
CHECK_OFFSET(c_physlib_world_settings_writer, gravity, 0xe0);
CHECK_OFFSET(c_physlib_world_settings_writer, solver_error_scale, 0x164);
CHECK_OFFSET(c_physlib_world_settings_writer, solver_velocity_scale, 0x168);
CHECK_OFFSET(c_physlib_world_settings_writer, solver_friction_scale, 0x16c);
CHECK_OFFSET(c_physlib_world_settings_writer, solver_coupling_scale, 0x178);
CHECK_OFFSET(c_physlib_world_settings_writer, solver_iteration_count, 0x17c);
CHECK_OFFSET(c_physlib_world_settings_writer, iteration_time_fraction, 0x180);
CHECK_OFFSET(c_physlib_world_settings_writer, contact_coupling_scale, 0x1a8);
CHECK_OFFSET(c_physlib_world_settings_writer, contact_iteration_fraction, 0x1ac);
CHECK_SIZE(c_physlib_world_settings_writer, 0x1b0);

/* Copy the world's gravity, broad phase bounds, sleep test intervals, solver settings and collision options
   into the snapshot.
   The broad phase searches for bodies whose bounding boxes overlap.
   The penetration limit must be nonzero. The snapshot stores the penetration increment as a fraction
   of that limit. The destination's weld alignment limit stays unchanged. */
void __cdecl physlib_world_export_settings(
	c_physlib_world_settings_reader const *world, s_physlib_world_settings_snapshot *out);

/* Apply gravity, sleep test intervals and solver settings from the description to the world.
   The description has the layout of s_physlib_world_settings in physlib_world_settings.h.
   The solver iteration count must be nonzero. The world divides the step equally among the
   iterations and sets the friction scale to half the error scale.
   Broad phase bounds and collision options stay unchanged. */
void __cdecl physlib_world_apply_settings(c_physlib_world_settings_writer *world, void const *description);

#endif
