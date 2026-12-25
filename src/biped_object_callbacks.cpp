// @flags /O2 /arch:SSE /Gr
/* These callbacks in g_object_type_biped adjust a biped's placement and orientation, report its state
   to object functions and clear references when objects or scenery disappear. */

#include "string_handles.h"
#include <math.h>
#include "base_definitions.h"
#include "globals.h"
#include "biped_object_callbacks.h"
#include "render_light_setup.h"
#include "game_subsystem_callbacks.h"
#include "game_engine_defaults.h"
#include "bipeds.h"

struct s_biped_creation_data
{
	long definition_index;
	byte unknown04[0x1c - 4];
	real spawn_x;
	real spawn_y;
	real spawn_z;
	byte unknown28[0x34 - 0x28];
	real up_x;
	real up_y;
	real up_z;
};

struct s_biped_callback_view
{
	long definition_index;
	byte unknown04[0x14 - 4];
	long parent_object_index;
	byte unknown18[0x40 - 0x18];
	byte unknown40[0x88 - 0x40];
	real vx;
	real vy;
	real vz;
	byte unknown94[0x34b - 0x94];
	byte ragdoll_state;
	byte unknown34c[4];
	long ground_probe_time;
	long ground_surface_index;
	long ground_sector_index;
	long ground_instance_index;
	long ground_object_index;
	long ground_bsp_key;
	byte unknown368[0x390 - 0x368];
	long melee_target_index;
	byte unknown394[0x39d - 0x394];
	byte stun_ticks;
	byte unknown39e[0x3dc - 0x39e];
	byte physics_mode;
};

struct s_biped_callback_header
{
	byte unknown00[8];
	s_biped_callback_view *object;
};

struct s_biped_callback_definition
{
	byte unknown00[0x264];
	union
	{
		byte flags_byte;
		struct
		{
			dword flag0 : 1;
			dword flag1 : 1;
			dword flag2 : 1;
			dword can_follow_surfaces : 1;
			dword is_flying : 1;
		};
	};
	byte unknown268[0x270 - 0x268];
	real radius;
	byte unknown274[0x2dc - 0x274];
	real flying_max_velocity;
};

struct s_biped_ragdoll_count_view
{
	byte unknown00[0x1130];
	long active_ragdoll_count;
};

static inline s_biped_callback_view *biped_callback_object_get(long index)
{
	return ((s_biped_callback_header *)g_object_headers->data)[index & 0xffff].object;
}

static inline s_biped_callback_definition *biped_callback_definition_get(s_biped_callback_view *object)
{
	return (s_biped_callback_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
}

// Forgets the last ground probe and the ground it found, because the structure is about to be unloaded.
// @retail 0xdc450
void __stdcall biped_on_bsp_unload(long index)
{
	s_biped_callback_view *object = biped_callback_object_get(index);

	object->ground_surface_index = NONE;
	object->ground_sector_index = NONE;
	object->ground_instance_index = NONE;
	object->ground_object_index = NONE;
	object->ground_bsp_key = NONE;
	object->ground_probe_time = NONE;
}

// Raises the spawn point by the collision radius along the up vector, for a biped that does not fly and whose
// origin is at the center of its collision shape instead of its bottom (bit 0 of the physics flags).
// @retail 0xdc4c0
void __stdcall biped_offset_spawn_by_radius(s_biped_creation_data *creation_data)
{
	s_biped_callback_definition *tag = biped_callback_definition_get((s_biped_callback_view *)creation_data);

	if ((tag->flags_byte & 1) && !TEST_FIELD_BIT(tag->is_flying))
	{
		real scale = tag->radius;

		creation_data->spawn_x = creation_data->up_x * scale + creation_data->spawn_x;
		creation_data->spawn_y = creation_data->up_y * scale + creation_data->spawn_y;
		creation_data->spawn_z = creation_data->up_z * scale + creation_data->spawn_z;
	}
}

// Takes the biped out of the count of active ragdolls. A ragdoll_state of 1 is a ragdoll that is still awake.
// @retail 0xdc550
void __stdcall biped_on_remove(long index)
{
	s_biped_callback_view *object = biped_callback_object_get(index);

	if (object->ragdoll_state == 1)
		((s_biped_ragdoll_count_view *)g_current_game)->active_ragdoll_count--;
}

// Drops the melee target when that object (value) is removed.
// @retail 0xdc580
void __stdcall biped_on_object_removed(long index, long value)
{
	s_biped_callback_view *object = biped_callback_object_get(index);

	if (object->melee_target_index == value)
		object->melee_target_index = NONE;
}

// The flight query (0x6000542) always succeeds and reports whether physics mode 2 is active.
// The stun query (0x70000c9) succeeds only during stun. The speed fraction (0xc0005a4) requires a
// positive maximum flying speed. Success stores a value from 0 to 1 and sets flag if it is positive.
// @retail 0xde3b0
bool __stdcall biped_query_function_value(long index, long code, real *out, bool *flag)
{
	s_biped_callback_view *object = biped_callback_object_get(index);
	s_biped_callback_definition *tag = biped_callback_definition_get(object);
	bool result = false;
	real value = 0.0f;
	real clamped;

	switch (code)
	{
	case _animation_mode_flying:
		if (object->physics_mode == 2)
			value = 1.0f;
		goto clamp;
	case 0x70000c9:
		if (object->stun_ticks > 0)
		{
			value = 1.0f;
			result = true;
			clamped = value;
			goto store;
		}
		break;
	case 0xc0005a4:
		if (tag->flying_max_velocity > 0.0f)
		{
			value = (real)sqrt(object->vx * object->vx + object->vy * object->vy + object->vz * object->vz) / tag->flying_max_velocity;
clamp:
			result = true;
			if (value < 0.0f)
				clamped = 0.0f;
			else if (value > 1.0f)
				clamped = 1.0f;
			else
				clamped = value;
store:
			*out = clamped;
			*flag = value > 0.0f;
		}
		break;
	}
	return result;
}

// Keeps the forward vector (a) of a moved biped horizontal and its up vector (b) vertical. Either may be
// null. Bipeds that are attached, that can follow surfaces or that are fallen bodies (mode 3) may tilt.
// @retail 0xdffa0
void __stdcall biped_stay_upright_on_move(long index, long unused, vector3f *a, vector3f *b)
{
	s_biped_callback_view *object = biped_callback_object_get(index);

	if (object->parent_object_index == NONE)
	{
		s_biped_callback_definition *tag = biped_callback_definition_get(object);

		if (!TEST_FIELD_BIT(tag->can_follow_surfaces) && object->physics_mode != 3)
		{
			if (b)
			{
				if (b->k != g_real_math_up3d->k)
					*b = *g_real_math_up3d;
			}
			if (a)
			{
				if (a->k != 0.0f)
				{
					a->k = 0.0f;
					if (vector3f_normalize_get_length(a) == g_math_real_zero)
						*a = *g_real_math_forward3d;
				}
			}
		}
	}
}
