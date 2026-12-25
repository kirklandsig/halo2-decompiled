// @flags /O2 /arch:SSE /Gr
/* These callbacks in g_object_type_biped adjust a biped's placement and orientation, report its state
   to object functions and clear references when objects or scenery disappear. */

#include "string_handles.h"
#include <math.h>
#include "base_definitions.h"
#include "globals.h"
#include "biped_object_callbacks.h"
#include "render_light_setup.h"
#include "unit_record.h"
#include "object_placement_data.h"
#include "object_tag_definitions.h"

enum
{
	_biped_function_stunned = 0x70000c9,
	_biped_function_flight_speed_fraction = 0xc0005a4,
	_biped_ragdoll_awake = 1,
	k_raise_spawn_by_radius = 1,
	_biped_follows_surfaces_bit = 3,
	_biped_flies_bit = 4
};

CHECK_OFFSET(s_biped_definition, biped.physics.flying_physics.max_velocity, 0x2dc);

// Forgets the last ground probe and the ground it found, because the structure is about to be unloaded.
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

// A nonflying biped can start one collision radius above its placement point.
// @retail 0xdc4c0
void __stdcall biped_offset_spawn_by_radius(s_object_placement_data *placement)
{
	s_biped_definition *tag = (s_biped_definition *)g_tag_instances[placement->tag_index & 0xffff].bytes;

	if ((*(byte *)&tag->biped.physics.flags & k_raise_spawn_by_radius) &&
		!TEST_FIELD_BIT((tag->biped.physics.flags >> _biped_flies_bit) & 1))
	{
		real radius = tag->biped.physics.radius;

		placement->position.x = placement->up.i * radius + placement->position.x;
		placement->position.y = placement->up.j * radius + placement->position.y;
		placement->position.z = placement->up.k * radius + placement->position.z;
	}
}

// Only awake ragdolls contribute to the active count.
// @retail 0xdc550
void __stdcall biped_on_remove(long biped_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);

	if (biped->ragdoll_mode == _biped_ragdoll_awake)
		g_current_game->active_ragdoll_count--;
}

// Forget a melee target that has disappeared.
// @retail 0xdc580
void __stdcall biped_on_object_removed(long biped_index, long removed_object_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);

	if (biped->melee_target_index == removed_object_index)
		biped->melee_target_index = NONE;
}

// Flight always has a value. Stun needs time left on its timer, and speed needs
// a positive flight limit. Leave both outputs untouched for an unavailable function.
// @retail 0xde3b0
bool __stdcall biped_query_function_value(long biped_index, long function_name, real *magnitude, bool *active)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);
	s_biped_definition *tag = (s_biped_definition *)g_tag_instances[biped->definition_index & 0xffff].bytes;
	bool result = false;
	real value = 0.0f;
	real clamped;

	switch (function_name)
	{
	case _animation_mode_flying:
		if (biped->physics_mode == _biped_physics_flying)
			value = 1.0f;
		goto clamp;
	case _biped_function_stunned:
		if (biped->biped_stun_ticks > 0)
		{
			value = 1.0f;
			result = true;
			clamped = value;
			goto store;
		}
		break;
	case _biped_function_flight_speed_fraction:
		if (tag->biped.physics.flying_physics.max_velocity > 0.0f)
		{
			value = (real)sqrt(biped->linear_velocity.i * biped->linear_velocity.i +
				biped->linear_velocity.j * biped->linear_velocity.j +
				biped->linear_velocity.k * biped->linear_velocity.k) / tag->biped.physics.flying_physics.max_velocity;
clamp:
			result = true;
			if (value < 0.0f)
				clamped = 0.0f;
			else if (value > 1.0f)
				clamped = 1.0f;
			else
				clamped = value;
store:
			*magnitude = clamped;
			*active = value > 0.0f;
		}
		break;
	}
	return result;
}

// Attached bipeds, surface followers and ragdolls may tilt. Otherwise level
// whichever axes the caller supplied.
// @retail 0xdffa0
void __stdcall biped_stay_upright_on_move(long biped_index, long unused, vector3f *forward, vector3f *up)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);

	if (biped->parent_index == NONE)
	{
		s_biped_definition *tag = (s_biped_definition *)g_tag_instances[biped->definition_index & 0xffff].bytes;

		if (!TEST_FIELD_BIT((tag->biped.physics.flags >> _biped_follows_surfaces_bit) & 1) &&
			biped->physics_mode != _biped_physics_ragdoll)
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
