// @flags /O2 /arch:SSE /Gr
#include "unknown_11c920.h"
#include "slot_handler.h"
#include "unknown_1f4460.h"
#include "props.h"

/* slot type 0x20 */

struct s_slot_20
{
	s_slot_header header;
	bool unknown0c;
	bool unknown0d;
	byte unknown0e[2];
	long unknown10;
	long unknown14;
	s_location_view unknown18;
	byte unknown2c[0x40 - 0x2c];
};

short __stdcall function_1be4b0(long actor_index);
short __stdcall function_1be6e0(long actor_index, s_slot *slot, bool active);
bool __stdcall function_1be630(long actor_index, s_slot *slot);
void __stdcall function_1c1520(long actor_index, s_slot *slot, long index);
bool __stdcall function_1be840(long actor_index, s_slot *slot);
void __stdcall function_1be8f0(long actor_index, s_slot *slot);
void function_26bfa0(long object_index, long *location_index, s_location_view *location);
void function_1f86a0(long index);

struct s_character_a50
{
	byte unknown00[4];
	real unknown4;
};

long function_1e4a50(long index);
bool function_26fc80(long actor_index, long object_index, real distance, void *path, point3f *point);
bool function_e4050(long object_index);

s_type_5cfb45 *function_25d670(long prop_ref_index);
real normalize2d(point2f *v);
bool function_1f57f0(long actor_index, long animation, long const *target);
bool function_1be410(point3f *point, long actor_index, long object_index);
point3f *function_b9dd0(long object_index, point3f *result);
bool function_1f8100(long actor_index, point3f const *origin, point3f const *target);

// @retail 0x1be4b0
short __stdcall function_1be4b0(long actor_index)
{
	struct { point3f origin; point3f point; } geometry;
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;
	if (actor->prop_index != NONE && actor->unknown348 != NONE)
	{
		if (object_get(actor->unknown018)->type == 0)
		{
			function_b9dd0(actor->unknown348, &geometry.point);
			real x = actor->position.x - geometry.point.x;
			real y = actor->position.y - geometry.point.y;
			real z = actor->position.z - geometry.point.z;
			real distance = z * z;
			distance += x * x;
			distance += y * y;
			if (distance < 16.0f && function_1be410(&geometry.point, actor_index, actor->unknown348))
			{
				geometry.origin = geometry.point;
				geometry.origin.x -= object_get(actor->unknown348)->unknown03c;
				geometry.origin.z = actor->position.z;
				if (function_1f8100(actor_index, &geometry.origin, &geometry.point))
				{
					result = 3;
					goto done;
				}
			}
		}
	}
done:
	return result;
}

// @retail 0x1be6e0
short __stdcall function_1be6e0(long actor_index, s_slot *slot, bool active)
{
	s_slot *volatile *local_0 = &slot;
	s_slot_20 *state = (s_slot_20 *)*local_0;
	short result = g_46fbe4;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->prop_index != NONE && state->unknown10 != NONE &&
		(actor->unknown348 == state->unknown10 || state->unknown0d))
	{
		vector3f const *velocity = &object_get(state->unknown10)->velocity;
		if (state->unknown0c || velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k < 0.1f * 0.1f)
		{
			result = g_46fbe8;
			s_slot_object_view *unit = object_get(actor->unknown018);
			if (unit->type == 0 && state->unknown0d && !function_e4050(actor->unknown018) &&
				*(short *)((byte *)unit + 0x34c) == NONE)
			{
				point3f const *point = &function_25d670(actor->prop_index)->position;
				point2f direction;
				direction.x = point->x - actor->position.x;
				direction.y = point->y - actor->position.y;
				if (normalize2d(&direction) > 0.0f)
					function_1f57f0(actor_index, 0x700002c, (long const *)&direction);
				result = g_46fbe4;
			}
		}
	}
	return result;
}

/* where the actor goes to reach the object */
// score 46 (was 46): the point argument travels on the stack here and in EAX
// in retail, because function_26fc80 takes its point argument in EBX in
// retail and on the stack in our build.
// @retail 0x1be410
bool function_1be410(point3f *point, long actor_index, long object_index)
{
	s_slot_object_view *object = object_get(object_index);
	real distance = 0.2f;
	s_character_a50 *character = (s_character_a50 *)function_1e4a50(actor_get(actor_index)->unknown054);
	byte path[0x70];

	if (character)
		distance = character->unknown4;
	if (!function_26fc80(actor_index, object_index, distance, path, point))
	{
		*point = object->unknown030;
		point->z += object->unknown03c;
	}
	return true;
}

// @retail 0x1be630
bool __stdcall function_1be630(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE && actor->unknown348 != NONE)
	{
		s_slot_20 *state = (s_slot_20 *)slot;

		function_26bfa0(actor->unknown348, &state->unknown14, &state->unknown18);
		if (state->unknown14 != NONE)
		{
			state->unknown10 = actor->unknown348;
			function_1f86a0(actor_index);
			result = true;
		}
	}
	return result;
}

// @retail 0x1be6b0
void __stdcall function_1be6b0(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->unknown228 = false;
}

// @retail 0x1be840
bool __stdcall function_1be840(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_slot_20 *state = (s_slot_20 *)slot;

	if (state->unknown10 == NONE)
		result = false;
	else if (actor->unknown348 == state->unknown10 || state->unknown0d)
	{
		if (state->unknown0c)
		{
			if (object_get(actor->unknown018)->type != 0)
				result = false;
			else if (function_e4050(actor->unknown018))
				state->unknown0d = true;
		}
		else if (!function_1f4460(actor_index, &state->unknown18.point, state->unknown14, state->unknown10, false))
			result = false;
	}
	return result;
}

// @retail 0x1be9d0
void __stdcall function_1be9d0(long actor_index, s_slot *slot)
{
	s_slot_20 *state = (s_slot_20 *)slot;

	state->unknown10 = NONE;
}

long g_46fbcc = 0x1ff8;

// retail sets mask at start-up (0x377db0) from the constant at 0x46fbcc
s_slot_handler_2 g_47ed58 =
{
	{
		0x20, 2, 0, -2, 0,
		function_1be4b0, function_1be6e0, function_1be630, function_1be6b0, NONE, {0},
		0, 0, function_1c1520, function_1be9d0, 0, 0, 0
	},
	(t_slot_proc)function_1be840, slot_proc_nothing, function_1be8f0
};
static c_slot_mask_initializer initialize_mask_47ed58(g_47ed58.head.mask, g_46fbcc);

bool function_1f8160(long actor_index, signed char const *types, point3f const *target, bool force);

// score 36 (was 36): the point argument is passed to function_1be410 on the
// stack here and in EAX in retail, which moves the stores of the slot state
// around as well.
// @retail 0x1be8f0
void __stdcall function_1be8f0(long actor_index, s_slot *slot)
{
    s_actor_view *actor = actor_get(actor_index);
    s_slot_object_view *unit = object_get(actor->unknown018);
    s_slot_20 *state = (s_slot_20 *)slot;
    if ((actor->unknown348 == state->unknown10 || state->unknown0d) && !state->unknown0c &&
        unit->type == 0 && state->unknown10 != NONE)
    {
        actor->unknown41c = 3;
        actor->unknown420 = 6;
        *(long *)&actor->unknown424 = state->unknown10;
        point3f point;
        if (function_1be410(&point, actor_index, state->unknown10) && function_1f8160(actor_index, NULL, &point, false))
        {
            actor->unknown228 = true;
            state->unknown0c = true;
        }
    }
    else
    {
        actor->unknown41c = 3;
        actor->unknown420 = 2;
    }
}
