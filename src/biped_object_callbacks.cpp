// @flags /O2 /arch:SSE /Gr
/* These callbacks in g_object_type_biped adjust a biped's placement and orientation, report its state
   to object functions (named values that drive effects, tints and sounds), clear references when
   objects or scenery disappear and drop removed bodies
   from the count of active ragdolls (bodies moved by physics). The object slot holds the
   biped's current state. Its tag supplies the shared settings for that kind of biped. */

#include "string_handles.h"
#include <math.h>
#include "base_definitions.h"
#include "globals.h"
#include "tag_links.h"
#include "biped_object_callbacks.h"
#include "bipeds.h"
#include "vector_magnitudes.h"
#include "unit_record.h"
#include "object_placement_data.h"
#include "object_tag_definitions.h"

enum
{
	// String handles for object function names (see string_handles.h).
	_biped_function_stunned = 0x70000c9,
	_biped_function_flight_speed_fraction = 0xc0005a4,
	// Bit number in biped.physics.flags.
	_biped_flies_bit = 4
};

CHECK_OFFSET(s_biped_definition, biped.physics.flying_physics.max_velocity, 0x2dc);

// Forgets the last ground probe and the ground it found, because the structure BSP is about to be unloaded.
// The BSP is the loaded part of the level, whose surfaces the biped remembers by their indices.
// @retail 0xdc450
void __stdcall biped_on_bsp_unload(long biped_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);

	biped->ground_surface_index = NONE;
	biped->ground_sector_index = NONE;
	biped->ground_instance_index = NONE;
	biped->ground_object_index = NONE;
	biped->ground_bsp_key = NONE;
	biped->ground_probe_time = NONE;
}

// Raises the spawn point of a nonflying biped with a centered collision shape by one radius along
// the placement's up axis. The biped's origin is the center of its lower sphere.
// @retail 0xdc4c0
void __stdcall biped_offset_spawn_by_radius(s_object_placement_data *placement)
{
	s_biped_definition *definition = (s_biped_definition *)g_tag_instances[placement->tag_index & k_tag_index_mask].bytes;

	// The first flag is read as a byte to match the original's code.
	if ((*(byte *)&definition->biped.physics.flags & k_biped_centered_shape) &&
		!TEST_FIELD_BIT((definition->biped.physics.flags >> _biped_flies_bit) & 1))
	{
		real radius = definition->biped.physics.radius;

		placement->position.x = placement->up.i * radius + placement->position.x;
		placement->position.y = placement->up.j * radius + placement->position.y;
		placement->position.z = placement->up.k * radius + placement->position.z;
	}
}

// Removes the biped from the active ragdoll count if its ragdoll is still in active mode.
// Freezing a ragdoll already removes it from the count.
// @retail 0xdc550
void __stdcall biped_on_remove(long biped_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);

	if (biped->ragdoll_mode == _ragdoll_active)
		g_current_game->active_ragdoll_count--;
}

// Clears the lunge target if it is the removed object, before its slot can be reused.
// @retail 0xdc580
void __stdcall biped_on_object_removed(long biped_index, long removed_object_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);

	if (biped->melee_target_index == removed_object_index)
		biped->melee_target_index = NONE;
}

// Returns true if it supplies the magnitude and active state for flight, stun or flight speed fraction.
// Flight always has a value, even when the biped is not flying. Stun needs time left on its timer,
// and speed needs a positive flight limit. An unavailable function returns false and leaves both
// outputs untouched.
// @retail 0xde3b0
bool __stdcall biped_query_function_value(long biped_index, long function_name, real *magnitude, bool *active)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);
	s_biped_definition *definition = (s_biped_definition *)g_tag_instances[biped->definition_index & k_tag_index_mask].bytes;
	bool has_value = false;
	real raw_magnitude = 0.0f;
	real clamped_magnitude;

	switch (function_name)
	{
	// The flight mode doubles as the name of a zero-or-one object function.
	case _animation_mode_flying:
		if (biped->physics_mode == _biped_physics_flying)
			raw_magnitude = 1.0f;
		goto clamp_magnitude;
	case _biped_function_stunned:
		if (biped->biped_stun_ticks > 0)
		{
			raw_magnitude = 1.0f;
			has_value = true;
			clamped_magnitude = raw_magnitude;
			goto store_outputs;
		}
		break;
	case _biped_function_flight_speed_fraction:
		if (definition->biped.physics.flying_physics.max_velocity > 0.0f)
		{
			raw_magnitude = (real)sqrt(biped->linear_velocity.i * biped->linear_velocity.i +
				biped->linear_velocity.j * biped->linear_velocity.j +
				biped->linear_velocity.k * biped->linear_velocity.k) /
				definition->biped.physics.flying_physics.max_velocity;
clamp_magnitude:
			has_value = true;
			if (raw_magnitude < 0.0f)
				clamped_magnitude = 0.0f;
			else if (raw_magnitude > 1.0f)
				clamped_magnitude = 1.0f;
			else
				clamped_magnitude = raw_magnitude;
store_outputs:
			*magnitude = clamped_magnitude;
			*active = raw_magnitude > 0.0f;
		}
		break;
	}
	return has_value;
}

// Keeps a moved biped upright by leveling its forward axis and setting its up axis to vertical.
// Either axis may be omitted. Attached bipeds, surface followers and fallen bodies (_biped_physics_fallen)
// may tilt. A fallen body may tilt even before its ragdoll starts.
// @retail 0xdffa0
void __stdcall biped_stay_upright_on_move(long biped_index, long position_address, vector3f *forward, vector3f *up)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);

	if (biped->parent_index == NONE)
	{
		s_biped_definition *definition = (s_biped_definition *)g_tag_instances[biped->definition_index & k_tag_index_mask].bytes;

		if (!TEST_FIELD_BIT((definition->biped.physics.flags >> _biped_align_to_surface_bit) & 1) &&
			biped->physics_mode != _biped_physics_fallen)
		{
			if (up)
			{
				if (up->k != g_real_math_up3d->k)
					*up = *g_real_math_up3d;
			}
			if (forward)
			{
				if (forward->k != 0.0f)
				{
					forward->k = 0.0f;
					if (vector3f_normalize_get_length(forward) == g_math_real_zero)
						*forward = *g_real_math_forward3d;
				}
			}
		}
	}
}
