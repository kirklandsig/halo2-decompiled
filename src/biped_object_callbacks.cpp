// @flags /O2 /arch:SSE /Gr
/* Short callbacks of the biped object type, called through its definition g_object_type_biped: placing,
   removal, the loss of a structure or of a melee target, values for the object's functions, and the
   correction of its axes when it moves. The larger callbacks are in bipeds.cpp. */

#include <math.h>
#include "base_definitions.h"
#include "globals.h"

struct s_dc_object
{
	long definition_index;
	byte unknown04[0x14 - 4];
	long parent_object_index;
	byte unknown18[4];
	real spawn_x;
	real spawn_y;
	real spawn_z;
	byte unknown28[0x34 - 0x28];
	real up_x;
	real up_y;
	real up_z;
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

struct s_dc_header
{
	byte unknown00[8];
	s_dc_object *object;
};

struct s_dc_tag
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

struct s_dc_options
{
	byte unknown00[0x1130];
	long active_ragdoll_count;
};

real vector3f_normalize_get_length(vector3f *v);

static inline s_dc_object *dc_object_get(long index)
{
	return ((s_dc_header *)g_object_headers->data)[index & 0xffff].object;
}

static inline s_dc_tag *dc_tag_get(s_dc_object *object)
{
	return (s_dc_tag *)g_tag_instances[object->definition_index & 0xffff].bytes;
}

// Forgets the last ground probe and the ground it found, because the structure is about to be unloaded.
// @retail 0xdc450
void __stdcall biped_on_bsp_unload(long index)
{
	s_dc_object *object = dc_object_get(index);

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
void __stdcall biped_offset_spawn_by_radius(s_dc_object *object)
{
	s_dc_tag *tag = dc_tag_get(object);

	if ((tag->flags_byte & 1) && !TEST_FIELD_BIT(tag->is_flying))
	{
		real scale = tag->radius;

		object->spawn_x = object->up_x * scale + object->spawn_x;
		object->spawn_y = object->up_y * scale + object->spawn_y;
		object->spawn_z = object->up_z * scale + object->spawn_z;
	}
}

// Takes the biped out of the count of active ragdolls. A ragdoll_state of 1 is a ragdoll that is still awake.
// @retail 0xdc550
void __stdcall biped_on_remove(long index)
{
	s_dc_object *object = dc_object_get(index);

	if (object->ragdoll_state == 1)
		((s_dc_options *)g_current_game_options)->active_ragdoll_count--;
}

// Drops the melee target when that object (value) is removed.
// @retail 0xdc580
void __stdcall biped_on_object_removed(long index, long value)
{
	s_dc_object *object = dc_object_get(index);

	if (object->melee_target_index == value)
		object->melee_target_index = NONE;
}

// Gives one of three values by name, from 0 to 1: whether the biped is in flying physics (0x6000542), whether
// it is stunned (0x70000c9), and its speed as a fraction of its maximum flying speed (0xc0005a4). flag tells
// whether the value is above 0. Returns false for another name, for a biped that is not stunned, and for one
// that has no flying speed.
// @retail 0xde3b0
bool __stdcall biped_query_function_value(long index, long code, real *out, bool *flag)
{
	s_dc_object *object = dc_object_get(index);
	s_dc_tag *tag = dc_tag_get(object);
	bool result = false;
	real value = 0.0f;
	real clamped;

	switch (code)
	{
	case 0x6000542:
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
	s_dc_object *object = dc_object_get(index);

	if (object->parent_object_index == NONE)
	{
		s_dc_tag *tag = dc_tag_get(object);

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

void callback_empty();
void __stdcall callback_ignore_argument(dword value);
bool __stdcall biped_on_create(long biped_object_index, long a, long b);
void __stdcall biped_place(long biped_object_index, byte const *placement);
bool __stdcall biped_tick_movement_and_animation(long biped_object_index);
void __stdcall biped_late_update(long biped_object_index);
void __stdcall biped_on_physics_detached(long biped_object_index);
