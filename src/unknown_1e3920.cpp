// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_1E3920.CPP: the radius within which an actor counts as arrived */

#include "unknown_11c920.h"
#include "unknown_1fb7e0.h"
#include "props.h"
#include "ai_actor.h"
#include "globals.h"
#include "hud_messages.h"
#include "slot_handler.h"
#include "unknown_1e3920.h"
#include "vector_products.h"
#include <math.h>
#include <string.h>
#include "unknown_1e46c0.h"
#include "unknown_26b230.h"

long function_1e4a50(long index);

struct s_actor_reset_view_x
{
	byte field_000[0x290];
	vector3f a;
	vector3f b;
	vector3f c;
	byte field_2b4[0x7fc - 0x2b4];
	long field_7fc;
	long field_800;
	byte field_804[0xc];
	dword flags;
	vector3f field_814;
	real field_820;
	real field_824;
	vector3f field_828;
	vector3f field_834;
	vector3f field_840;
};

// @retail 0x1e3860
void function_1e3860(long actor_index)
{
	s_actor_reset_view_x *actor = (s_actor_reset_view_x *)actor_get(actor_index);
	actor->field_828 = actor->a;
	actor->field_834 = actor->b;
	actor->field_840 = actor->c;
	actor->flags = 0;
	actor->field_820 = 0.0f;
	actor->field_824 = 0.0f;
	actor->field_814 = *g_4687a4;
	actor->field_800 = NONE;
	actor->field_7fc = 0x6000086;
}

/* the actor's movement block of its character tag (function_1e4a50) */
struct s_character_movement_view
{
	byte unknown0[8];
	real arrival_radius;
};

// @retail 0x1e3920
real function_1e3920(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	real radius = actor->unknown4cc;

	if (radius == 0.0f)
	{
		s_moving_object *unit = moving_object_get(actor->unit_index);

		if (actor->unknown26c != NONE)
		{
			s_tag_element *element = function_1e5450(actor_index, moving_object_get(actor->unknown26c)->tag_index);

			if (element)
				radius = *(real *)((byte *)element + 0x18);
			if (radius <= 0.0f)
				radius = 0.5f;
		}
		else
		{
			s_tag_element *element;

			if (actor->unknown229 && (element = function_1e5450(actor_index, unit->tag_index)) != 0)
			{
				radius = *(real *)((byte *)element + 0x18);
				if (radius <= 0.0f) radius = 0.3f;
			}
			else
			{
				s_character_movement_view *movement = (s_character_movement_view *)function_1e4a50(actor->tag_index);

				if (movement)
					radius = movement->arrival_radius;
			}
			if (radius <= 0.0f)
				radius = 0.3f;
		}
	}

	if (radius > 0.2f)
		return radius;
	return 0.2f;
}

struct s_actor_point_request
{
	byte field_0[0x14];
	s_record_pool *pool;
	long iterator_index;
	long datum_index;
	long group_index;
	s_element_502420_member_iterator actors;
	short type;
	short mode;
	real radius;
	real radius_squared;
	long index;
	point3f point;
	long result_index;
	real squared_distance;
};

struct s_actor_point_group
{
	long field_0;
	point3f point;
	short field_10;
	short team;
	byte field_14[4];
	long first_actor;
	byte field_1c[0x50 - 0x1c];
};

bool function_1df560(short first, short second);

PRIVATE __forceinline s_actor_point_group *actor_point_next_group(s_actor_point_request *request)
{
	s_actor_point_group *result = NULL;
	if (g_4f55d0->active)
	{
		s_record_pool *pool = request->pool;
		long index = function_16bc00(pool, request->datum_index + 1);
		s_actor_point_group *group;
		if (index != NONE)
		{
			group = (s_actor_point_group *)(pool->data + pool->size * index);
			request->datum_index = index;
			request->iterator_index = (*(short *)group << 16) | index;
		}
		else
		{
			request->datum_index = pool->maximum_count;
			request->iterator_index = NONE;
			group = NULL;
		}
		*(s_actor_point_group **)((byte *)request + 0x10) = group;
		if (group)
			result = group;
		request->group_index = request->iterator_index;
	}
	return result;
}

// @retail 0x1e47d0
s_actor_moving *function_1e47d0(s_actor_point_request *request)
{
	s_actor_view *actor;
	for (;;)
	{
		if (request->index == NONE)
		{
			bool eligible = false;
			s_actor_point_group *group;
			while ((group = actor_point_next_group(request)) != NULL)
			{
				switch (request->type)
				{
				case 0: eligible = !function_1df560(group->team, request->mode); break;
				case 1: eligible = function_1df560(group->team, request->mode); break;
				case 2: eligible = true; break;
				}
				if (eligible)
				{
					vector3f delta;
					vector3d_from_points3d(&request->point, &group->point, &delta);
					if (sqrt(length_sq3f(&delta)) < request->radius + 6.0)
					{
						request->index = request->group_index;
						request->actors.next_index = ((s_actor_point_group *)g_502420->data)[request->index & 0xffff].first_actor;
						break;
					}
				}
			}
		}
		if (request->index == NONE)
		{
			actor = NULL;
			break;
		}
		while ((actor = element_502420_member_next(&request->actors)) != NULL)
		{
			vector3f delta;
			vector3d_from_points3d(&actor->position, &request->point, &delta);
			real squared = length_sq3f(&delta);
			if (squared < request->radius_squared)
			{
				request->result_index = request->actors.index;
				request->squared_distance = squared;
				goto done;
			}
		}
		request->index = NONE;
	}
done:
	return (s_actor_moving *)actor;
}

__forceinline void actor_point_iterator_initialize(s_record_pool_iterator *iterator)
{
	if (g_4f55d0->active)
	{
		iterator->data = g_502420;
		iterator->index = NONE;
		iterator->datum_index = NONE;
	}
}

// @retail 0x1e4770
void function_1e4770(s_actor_point_request *request, short mode, const point3f *point, short type, real radius)
{
	const short *type_reference = &type;
	request->mode = mode;
	request->type = *type_reference;
	request->radius = radius;
	request->radius_squared = radius * radius;
	request->point = *point;
	request->index = NONE;
	request->result_index = NONE;
	actor_point_iterator_initialize((s_record_pool_iterator *)&request->pool);
	request->index = NONE;
}

long function_1e4a10(long index);
real function_30bf0(vector3f *vector);

struct s_actor_impulse_view
{
	byte field_0[0x18];
	long unit_index;
	byte field_1c[0x54 - 0x1c];
	long tag_index;
	byte field_58[0x3b8 - 0x58];
	bool active;
	byte field_3b9[3];
	real magnitude;
	vector3f direction;
};

struct s_character_impulse_view
{
	byte field_0[0x50];
	real threshold;
};

// @retail 0x1e28b0
void function_1e28b0(long actor_index, const vector3f *direction, real magnitude)
{
	s_actor_impulse_view *actor = (s_actor_impulse_view *)actor_moving_get(actor_index);
	s_character_impulse_view *definition = (s_character_impulse_view *)function_1e4a10(actor->tag_index);
	if (definition && magnitude > definition->threshold)
	{
		actor->active = true;
		actor->magnitude = magnitude;
		actor->direction = *direction;
		if (function_30bf0(&actor->direction) == 0.0f)
			actor->direction = *g_4687a8;
	}
}

__forceinline void actor_direction_between_points(const point3f *position, const s_type_c3b527 *target, vector3f *direction)
{
	function_210c90(position, target, direction);
}

// @retail 0x1e3370
bool function_1e3370(long actor_index, void *unknown)
{
	vector3f *direction = (vector3f *)unknown;
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;
	if (!actor->unknown007)
	{
		if (actor->unknown5d0)
			*direction = actor->unknown5ec;
		else if (actor->unknown50c)
		{
			const s_type_c3b527 *target = &actor->unknown4ec;
			const point3f *position = &actor->position;
			actor_direction_between_points(position, target, direction);
		}
		else
			goto done;
		result = true;
		if (function_30bf0(direction) == 0.0f)
			result = false;
	}
done:
	return result;
}

short actor_behavior_find_level(long owner_index, short type);

#pragma inline_depth(0)
// @retail 0x1e1e50
bool function_1e1e50(long actor_index, vector3f *direction)
{
	const long *index_reference = &actor_index;
	s_actor_moving *actor = (s_actor_moving *)(g_4f55f0->data + (*index_reference & 0xffff) * sizeof(s_actor_moving));
	bool result = false;
	if (actor->prop_index != NONE)
	{
		s_type_f95cd3 *view = function_25d700(actor->prop_index);
		if (view && *(short *)view > 6 && actor_behavior_find_level(*index_reference, 14) != NONE && actor->unknown722 > 0)
		{
			*direction = *(vector3f *)((byte *)actor + 0x758);
			result = direction->i * direction->i + direction->j * direction->j + direction->k * direction->k > 0.0f;
		}
	}
	return result;
}
#pragma inline_depth()


struct s_actor_periodic_view
{
	byte field_0[0x40];
	bool update_first;
	byte field_41;
	short first_ticks;
	bool update_second;
	byte field_45;
	short second_ticks;
};

struct s_ai_periodic_view
{
	byte field_0[6];
	short first_threshold;
	short first_maximum;
	bool first_used;
	byte field_b;
	short second_threshold;
	short second_maximum;
	bool second_used;
};

bool function_26c120(long actor_index);

// @retail 0x1e3790
void function_1e3790(long actor_index)
{
	s_actor_periodic_view *actor = (s_actor_periodic_view *)actor_moving_get(actor_index);
	actor->first_ticks++;
	actor->second_ticks++;
	bool first = false;
	bool eligible = function_26c120(actor_index);
	if (eligible)
	{
		s_game_time_globals *time = g_510c54;
		if (!((s_ai_periodic_view *)g_4f55d0)->first_used && actor->first_ticks > ((s_ai_periodic_view *)g_4f55d0)->first_threshold &&
			actor->first_ticks * time->rate > 0.5f)
		{
			actor->first_ticks = 0;
			((s_ai_periodic_view *)g_4f55d0)->first_used = true;
			first = true;
		}
		else if (actor->first_ticks > ((s_ai_periodic_view *)g_4f55d0)->first_maximum)
			((s_ai_periodic_view *)g_4f55d0)->first_maximum = actor->first_ticks;
	}
	actor->update_first = first;
	bool second = false;
	s_game_time_globals *time = g_510c54;
	if (!((s_ai_periodic_view *)g_4f55d0)->second_used && actor->second_ticks > ((s_ai_periodic_view *)g_4f55d0)->second_threshold &&
		actor->second_ticks * time->rate > 0.5f)
	{
		actor->second_ticks = 0;
		((s_ai_periodic_view *)g_4f55d0)->second_used = true;
		second = true;
	}
	else if (actor->second_ticks > ((s_ai_periodic_view *)g_4f55d0)->second_maximum)
		((s_ai_periodic_view *)g_4f55d0)->second_maximum = actor->second_ticks;
	actor->update_second = second;
}

struct s_actor_height_definition
{
	byte field_0[0x1a];
	short height_index;
};

struct s_height_table
{
	byte field_0[0x98];
	real heights[6];
};

struct s_height_globals
{
	byte field_0[0xc8];
	long count;
	s_height_table *table;
};

// @retail 0x1e20b0
real function_1e20b0(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_actor_height_definition *definition = (s_actor_height_definition *)function_1e4a50(actor->tag_index);
	short height_index = definition->height_index;
	real result;
	if (height_index == 7)
		result = 100000.0f;
	else
	{
		short index = (height_index < 6 ? height_index : 6) - 1;
		real height = 0.0f;
		s_height_globals *globals = (s_height_globals *)g_4e034c;
		if (index >= 0 && index < 6 && globals && globals->count > 0)
			height = globals->table->heights[index];
		result = (real)sqrt((height * 2.0f) * 6.417322635650635f);
	}
	return result;
}

struct s_actor_control_request
{
	long name;
	short mode;
	byte field_6[0x10 - 6];
	dword flags;
	vector3f movement;
	real first_scale;
	real second_scale;
	vector3f forward;
	vector3f first;
	vector3f second;
	vector3f third;
	byte field_58[0x7c - 0x58];
};

struct s_actor_control_view
{
	byte field_0[8];
	bool reset;
	byte field_9[0x18 - 9];
	long unit_index;
	byte field_1c[0x7fc - 0x1c];
	long name;
	byte field_800[0xc];
	short mode;
	byte field_80e[2];
	dword flags;
	vector3f movement;
	real first_scale;
	real second_scale;
	vector3f forward;
	vector3f first;
	vector3f second;
	vector3f third;
};

struct s_unit_control_view
{
	byte field_0[0x130];
	long simulation_index;
	byte field_134[8];
	long player_index;
};

struct s_unit_state_c6ef0;
class c_class_6a600;
void function_c6ef0(s_unit_state_c6ef0 *state);
void function_c6de0(long object_index, void *control);
void __stdcall function_cbf60(long unit_index, bool active);
void function_690d0(c_class_6a600 *world, long actor_index, const dword *state);

// @retail 0x1e4390
void function_1e4390(long actor_index)
{
	s_actor_control_view *actor = (s_actor_control_view *)actor_moving_get(actor_index);
	s_unit_control_view *unit = (s_unit_control_view *)moving_object_get(*(long volatile *)&actor->unit_index);
	if (unit->player_index == NONE || *((byte *)g_4e8c20 + 6))
	{
		s_actor_control_request state;
		function_c6ef0((s_unit_state_c6ef0 *)&state);
		state.name = actor->name;
		state.flags = actor->flags;
		state.movement = actor->movement;
		state.first_scale = actor->first_scale;
		state.second_scale = actor->second_scale;
		state.mode = actor->mode;
		state.forward = actor->forward;
		state.first = actor->first;
		state.second = actor->second;
		state.third = actor->third;
		if (actor->reset)
		{
			function_cbf60(*(long volatile *)&actor->unit_index, true);
			actor->reset = false;
		}
		function_c6de0(*(long volatile *)&actor->unit_index, &state);
		if (unit->simulation_index != NONE && !g_4cf772 && *(long *)((byte *)g_4cf77c + 8) != 0)
			function_690d0((c_class_6a600 *)g_4cf77c, unit->simulation_index, (const dword *)&state);
	}
}

#include "object_markers.h"
#include "location_zones.h"
#include "object_tag_definitions.h"

struct s_actor_object_sample
{
	point3f point;
	point3f center;
	vector3f direction;
	dword location[2];
	vector3f velocity;
};

long function_1e4990(long index);
void function_1e3a00(long object_index, s_actor_object_sample *sample);
void function_28f8d0(long index);
void function_caf90(long unit_index, point3f *position);
long function_baf40(long object_index);
long __stdcall function_cbd80(long object_index, long *holder_index);
void *function_1e5280(long actor_index, long key);
void function_118e80(long object_index, vector3f *forward);
real normalize2d(point2f *vector);
real function_267370(long object_index);


/* refreshes the cached movement state of an actor: whether its head marker lies in its cluster's zone, the
   vehicle it rides or is held by, and its forward, up and left vectors. Matches retail byte for byte; the
   named output pointer of the second cross and the zone helper's plane pointer give retail's operand order. */
// @retail 0x1e3b60
void function_1e3b60(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	byte *actor_bytes = (byte *)actor;
	if (actor->unknown007)
	{
		function_28f8d0(*(long *)(actor_bytes + 0x1c));
	}
	else
	{
		byte *movement = (byte *)function_1e4990(actor->tag_index);
		byte *object = (byte *)moving_object_get(actor->unit_index);
		long parent_index = *(long *)(object + 0x14);
		byte *parent = parent_index == NONE ? NULL : (byte *)moving_object_get(parent_index);
		short type = *(signed char *)(object + 0xaa);
		function_1e3a00(actor->unit_index, (s_actor_object_sample *)(actor_bytes + 0x22c));
		point3f point;
		function_caf90(actor->unit_index, &point);
		actor_bytes[0x265] = location_point_in_zone_inline((s_location *)(actor_bytes + 0x250), &point, NULL);
		actor->unknown229 = (movement[0] & 2) != 0 ||
			(type == 0 && *((byte *)moving_object_get(actor->unit_index) + 0x3dc) == 2);
		actor->unknown266 = false;
		actor_bytes[0x267] = 0;
		actor->unknown268 = false;
		actor_bytes[0x269] = 0;
		actor->unknown26c = NONE;
		*(short *)(actor_bytes + 0x270) = 0;
		actor->unknown274 = NONE;
		long carrier = parent && *(byte *)(parent + 0xaa) == 1 ? parent_index :
			*(byte *)(object + 0xaa) == 1 ? actor->unit_index : NONE;
		if (carrier != NONE)
		{
			long resolved = carrier;
			long root = function_baf40(carrier);
			if (((s_moving_object_header *)g_4e0300->data)[root & 0xffff].type == 1)
				resolved = root;
			byte *carrier_object = (byte *)moving_object_get(resolved);
			actor->unknown26c = resolved;
			if (*(long *)(carrier_object + 0x248) == actor->unit_index)
			{
				byte *definition = g_4e3b44[*(long *)carrier_object & 0xffff].bytes;
				if (*(short *)(definition + 0x1f0) != 6)
				{
					actor->unknown266 = true;
					*(short *)(actor_bytes + 0x270) = 1;
					if ((bool)((*(dword *)(definition + 0x1ec) >> 11) & 1))
					{
						if ((bool)((*(dword *)(definition + 0x1ec) >> 12) & 1))
						{
							actor->unknown229 = true;
							*(short *)(actor_bytes + 0x270) = ((bool)((*(dword *)(definition + 0x1ec) >> 13) & 1)) ? 2 : 4;
						}
						else if ((bool)((*(dword *)(definition + 0x1ec) >> 13) & 1))
							*(short *)(actor_bytes + 0x270) = 3;
						else
						{
							short mode = *(short *)(definition + 0x1f0);
							if (mode == 1 || mode == 0 || mode == 2)
								*(short *)(actor_bytes + 0x270) = 5;
						}
					}
				}
			}
		}
		parent_index = *(long *)(object + 0x14);
		if (parent_index != NONE)
		{
			s_moving_object_header *header = &((s_moving_object_header *)g_4e0300->data)[parent_index & 0xffff];
			if ((1 << header->type) & 3)
			{
				parent = header->object;
				if (*(long *)(parent + 0x24c) == actor->unit_index)
				{
					long holder = NONE;
					long held = function_cbd80(parent_index, &holder);
					if (held != NONE && function_1e5280(actor_index, *(long *)moving_object_get(held)))
					{
						actor->unknown268 = true;
						actor->unknown274 = holder;
					}
				}
				if (!actor->unknown268 && !actor->unknown266 && *(short *)(object + 0x1fc) != NONE)
				{
					s_unit_definition const *definition = (s_unit_definition const *)g_4e3b44[*(long *)parent & 0xffff].bytes;
					actor_bytes[0x269] = (byte)((*(dword *)((byte *)definition->unit.seats.address + *(short *)(object + 0x1fc) * 0xb0) >> 11) & 1);
				}
			}
		}
		if (*(long *)(object + 0x14) != NONE)
			actor_bytes[0x267] = !actor->unknown266;
		if (function_26c120(actor_index))
		{
			actor->unknown28c = NONE;
			actor_bytes[0x278] = 0;
		}
		actor->unknown264 = false;
		if (*(byte *)(object + 0xaa) == 0 && actor->unknown26c == NONE)
		{
			byte *unit = (byte *)moving_object_get(actor->unit_index);
			if (*(signed char *)(unit + 0x399) * g_510c54->rate >= 0.2f &&
				*(short *)(unit + *(short *)(unit + 0x346) + 0x36) == 0)
				actor->unknown264 = true;
		}
		if (actor->unknown266)
			function_118e80(actor->unknown26c, &actor->unknown290);
		else
			function_118e80(actor->unit_index, &actor->unknown290);
		if (!actor->unknown229)
		{
			if (normalize2d((point2f *)&actor->unknown290) > 0.0f)
				actor->unknown290.k = 0.0f;
			else
				actor->unknown290 = *g_4687a8;
		}
		if (actor->unknown268)
		{
			long held_index = actor->unknown274;
			s_moving_object_header *header = &((s_moving_object_header *)g_4e0300->data)[held_index & 0xffff];
			byte *held = header->object;
			byte held_bit = 0;
			if (header->type == 1)
				held_bit = (byte)((*(dword *)(g_4e3b44[*(long *)held & 0xffff].bytes + 0x1ec) >> 8) & 1);
			if (held_bit)
				function_118e80(held_index, (vector3f *)(actor_bytes + 0x29c));
			else
				*(vector3f *)(actor_bytes + 0x29c) = *(vector3f *)(held + 0x168);
		}
		else
			*(vector3f *)(actor_bytes + 0x29c) = *(vector3f *)(object + 0x168);
		*(vector3f *)(actor_bytes + 0x2a8) = *(vector3f *)(object + 0x18c);
		vector3f *left = (vector3f *)(actor_bytes + 0x2b4);
		vector3f *forward = (vector3f *)(actor_bytes + 0x2c0);
		cross3f_staged(g_4687b0, (vector3f *)(actor_bytes + 0x2a8), left);
		function_30bf0(left);
		cross3f_staged((vector3f *)(actor_bytes + 0x2a8), left, forward);
		*(long *)(actor_bytes + 0x2d0) = *(long *)(object + 0xec);
		*(long *)(actor_bytes + 0x2d4) = *(long *)(object + 0xf0);
		*(long *)(actor_bytes + 0x2d8) = *(long *)(object + 0x100);
		*(long *)(actor_bytes + 0x2dc) = *(long *)(object + 0xfc);
	}
	*(real *)(actor_bytes + 0x2cc) = function_267370(actor->unit_index);
	actor_bytes[0x2e0] = 0;
}

struct s_actor_child_limit_view
{
	byte field_0[0xbc];
	dword : 3;
	dword limited : 1;
	dword : 28;
	byte field_c0[0xe6 - 0xc0];
	short limit;
};

long function_25d810(long object_index, long actor_index, bool create);
long function_25c3a0(long actor_index, long prop_ref_index, short mode);
void function_264210(long actor_index, long prop_ref_index);
void function_25b9f0(long actor_index, long prop_ref_index, vector3f const *direction);
short ai_player_index_get(long player_index);
void function_10e9f0(long object_index, short channel, real value, real time);
bool function_1a8220(long index, short a, short b, long unknown, short c, short d, short e);

// @retail 0x1e2570
void __stdcall function_1e2570(long actor_index, word type, long object_index, real amount, long direction)
{
	long prop_ref_index = NONE;
	if (object_index != NONE)
	{
		prop_ref_index = function_25d810(object_index, actor_index, true);
		if (prop_ref_index != NONE)
		{
			s_prop_datum *reference = prop_ref_get(prop_ref_index);
			if (reference->tracking_index == NONE && g_470f10[reference->type].unknown8 == 2)
				function_25c3a0(actor_index, prop_ref_index, 3);
			function_264210(actor_index, prop_ref_index);
			s_type_f95cd3 *view = NULL;
			if (reference->tracking_index != NONE)
			{
				s_type_e5ff81 *tracking = tracking_get(reference->tracking_index);
				if (tracking)
					view = &tracking->view;
			}
			s_type_76cf92 *prop = prop_get(reference->prop_index);
			if (view)
			{
				if (prop->unknown25)
					view->unknown58 = amount * 0.2f + view->unknown58;
				else
					view->unknown58 = amount + view->unknown58;
				*(short *)((byte *)view + 0x28) = 0;
				view->unknown2a = true;
			}
			*(real *)((byte *)prop + 0x2c) += amount > 1.0f ? 1.0f : amount;
			if (reference->state < 1)
				prop_ref_index = NONE;
			if (prop->unknown25 && !prop->unknown23)
			{
				s_actor_view *actor = actor_get(actor_index);
				if (actor->unknown26c != NONE)
				{
					long player_index = *(long *)((byte *)ai_object_get(object_index) + 0x13c);
					if (player_index != NONE)
					{
						short player = ai_player_index_get(player_index);
						if (player == actor->unknown31c || player == NONE)
						{
							actor->unknown31c = player;
							real scaled_ticks = (real)g_510c54->field_2_3 * 0.6f;
							long rounded_ticks;
							__asm
							{
								fld scaled_ticks
								fistp rounded_ticks
							}
							actor->unknown31e += (short)rounded_ticks;
						}
					}
				}
			}
		}
		function_25b9f0(actor_index, prop_ref_index, (vector3f const *)direction);
	}
	byte *actor = (byte *)actor_get(actor_index);
	if (amount > 0.0f)
	{
		long time = g_510c54->game_time;
		/* the interval test looks the actor up again (retail forms the actor pointer with a lea) */
		if (*(long *)((byte *)actor_get(actor_index) + 0x308) == NONE
			|| time - *(long *)((byte *)actor_get(actor_index) + 0x308) > g_510c54->field_2_3)
		{
			if (*(long *)(actor + 0x18) != NONE)
				function_20ba60(3, *(long *)(actor + 0x18), object_index, NONE, type, NULL);
			*(long *)(actor + 0x308) = time;
		}
		*(real *)(actor + 0x318) += amount;
		if (*(long *)(actor + 0x18) != NONE)
		{
			actor = (byte *)actor_get(actor_index);
			short ticks = g_510c54->field_2_3 * 2;
			function_10e9f0(*(long *)(actor + 0x18), 12, 1.0f, 0.5f);
			*(short *)(actor + 0x6ce) = ticks;
		}
	}
	if (type == 11)
	{
		actor = (byte *)actor_get(actor_index);
		if (*(long *)(actor + 0x18) != NONE)
		{
			long child_index = *(long *)((byte *)ai_object_get(*(long *)(actor + 0x18)) + 0x10);
			s_actor_child_limit_view *first_definition = NULL;
			short count = 0;
			short limit = 50;
			while (child_index != NONE)
			{
				byte *child = (byte *)ai_object_get(child_index);
				if (child[0xaa] == 5)
				{
					s_actor_child_limit_view *definition = (s_actor_child_limit_view *)g_4e3b44[*(long *)child & 0xffff].bytes;
					if (TEST_FIELD_BIT(definition->limited))
					{
						if (!first_definition)
						{
							limit = definition->limit;
							first_definition = definition;
						}
						count++;
					}
				}
				child_index = *(long *)(child + 0xc);
			}
			if (count >= limit)
				function_1a8220(actor_index, 12, 1, 3, 1, NONE, 0);
		}
	}
}

#include "unknown_1fb7e0.h"
// @retail 0x1e18f0
void __fastcall function_1e18f0(long actor_index, long old_weapon, long player_index, long new_weapon)
{
 long const *player_reference = &player_index;
 long const *weapon_reference = &new_weapon;
 byte *player = g_4e8c24->data + (*player_reference & 0xffff) * 0x21c;
 real old_value = 0.0f;
 real new_value = 0.0f;
 if (old_weapon != NONE)
 {
  byte *object = *(byte **)(g_4e0300->data + (old_weapon & 0xffff) * 12 + 8);
  old_value = *(real *)(g_4e3b44[*(long *)object & 0xffff].bytes + 0x238);
 }
 if (*weapon_reference != NONE)
 {
  byte *object = *(byte **)(g_4e0300->data + (*weapon_reference & 0xffff) * 12 + 8);
  new_value = *(real *)(g_4e3b44[*(long *)object & 0xffff].bytes + 0x238);
 }
 if (new_value > old_value)
 {
  if (actor_get(actor_index)->unknown018 != NONE)
   function_20ba60(0xbc, actor_get(actor_index)->unknown018, *(long *)(player + 0x2c), NONE, NONE, 0);
 }
 else if (old_value > new_value)
 {
  if (actor_get(actor_index)->unknown018 != NONE)
   function_20ba60(0xbd, actor_get(actor_index)->unknown018, *(long *)(player + 0x2c), NONE, NONE, 0);
 }
 else if (actor_get(actor_index)->unknown018 != NONE)
  function_20ba60(0xbe, actor_get(actor_index)->unknown018, *(long *)(player + 0x2c), NONE, NONE, 0);
}


/* Actor equipment cleanup uses retail SSE arithmetic. */

#define g_4f55e8 (g_4f55dc[12])
long function_1e4a10(long character_index);
long function_1e4990(long character_index);
void function_d5c90(long unit_index, real *body, real *shield);
void __stdcall function_ccff0(long unit_index);
bool __stdcall function_cd0c0(long unit_index, long weapon_index, short mode);
short function_cccd0(long unit_index, short type, short count);
struct s_effect_owner;
void function_b7930(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall function_b7b40(void *creation);
void __stdcall function_b8540(long object_index);
void *character_grenade_settings_get(long character_index, short key);
struct s_203780;
union vector2f;
struct s_28dab2;
struct s_type_c3b527;
struct s_unit_request;
long __stdcall function_28dab0(long character_index, s_28dab2 const *placement);
void function_2036c0(long character_index, short mode, bool *enabled, bool *forced, real *value);
bool function_203900(short squad_index, real probability);
long __stdcall function_1e02f0(long entry_index, long squad_index, long unit_index, long perception_index, bool flag);
long __stdcall function_1e0160(long entry_index, long squad_index, long unit_index, bool flag);
long function_1e06b0(long tag_index);
point3f *function_210850(s_type_c3b527 const *point, point3f *out);
void function_11dfb0(vector3f *forward, vector3f *up, vector2f const *rotation);
void function_b9fc0(long object_index, vector3f *forward, vector3f *up);
real function_30bf0(vector3f *vector);
point3f *function_b9dd0(long object_index, point3f *position);
long function_cbd50(long unit_index, short weapon_index);
void function_b9c60(long object_index, bool flag);
bool function_e6900(long unit_index, s_unit_request *request);
void function_a7b30(long index);
void __stdcall swarm_delete(long perception_index);
void function_1e04a0(long primary_tag, long character_index, long unit_index, long secondary_tag, short grenade_type);


// @retail 0x1e0850
long __stdcall function_1e0850(long character_index, long squad_index, s_203780 const *placement, bool substitute)
{
	long actor_index = NONE;
	{
		byte *definition = g_4e3b44[character_index & 0xffff].bytes;
		long unit_index = NONE, perception_index = NONE;
		byte *flags = (byte *)function_1e4990(character_index);
		byte *squad = squad_index == NONE ? NULL : *(byte **)((byte *)g_4e0350 + 0x164) + (squad_index & 0xffff) * 0x74;
		if (substitute && squad && squad_index != NONE)
		{
			bool replace = true;
			while (replace && *(long *)(definition + 0x28) != NONE)
			{
				bool enabled = false;
				real probability = 0.0f;
				bool forced = false;
				function_2036c0(character_index, *(short *)(squad + 0x30), &enabled, &forced, &probability);
				replace = enabled ? function_203900((short)squad_index, probability) : forced;
				if (replace)
				{
					character_index = *(long *)(definition + 0x28);
					definition = g_4e3b44[character_index & 0xffff].bytes;
					flags = (byte *)function_1e4990(character_index);
				}
			}
		}
		if (flags)
		{
			bool flag = false;
			if (squad) flag = (*(dword *)(squad + 0x20) >> 10) & 1;
			byte const *data = (byte const *)placement;
			if (*flags & 1)
			{
				perception_index = function_28dab0(character_index, (s_28dab2 const *)placement);
			}
			else
			{
				byte creation[0xc4];
				function_b7930(creation, *(long *)(definition + 0x10), NONE, 0);
				function_210850((s_type_c3b527 const *)(data + 4), (point3f *)(creation + 0x1c));
				long variant = *(long *)(data + 0x30);
				if (!variant) variant = function_1e06b0(character_index);
				*(long *)(creation + 0xc) = variant;
				function_11dfb0((vector3f *)(creation + 0x28), (vector3f *)(creation + 0x34), (vector2f const *)(data + 0x14));
				unit_index = function_b7b40(creation);
				if (unit_index != NONE)
				{
					long primary = NONE, secondary = NONE;
					short grenade = NONE;
					byte *scenario = (byte *)g_4e0350;
					long primary_index = NONE;
					if (*(short *)(data + 0x22) != NONE) primary_index = *(short *)(data + 0x22);
					else if (squad && *(short *)(squad + 0x3c) != NONE) primary_index = *(short *)(squad + 0x3c);
					if (primary_index >= 0 && primary_index < *(long *)(scenario + 0x98)) primary = *(long *)(*(byte **)(scenario + 0x9c) + primary_index * 0x28 + 4);
					long secondary_index = NONE;
					if (*(short *)(data + 0x24) != NONE) secondary_index = *(short *)(data + 0x24);
					else if (squad && *(short *)(squad + 0x3e) != NONE) secondary_index = *(short *)(squad + 0x3e);
					if (secondary_index >= 0 && secondary_index < *(long *)(scenario + 0x98)) secondary = *(long *)(*(byte **)(scenario + 0x9c) + secondary_index * 0x28 + 4);
					short grenade_index = *(short *)(data + 0x2c);
					if (grenade_index - 1 != NONE) grenade = grenade_index - 1;
					else if (squad && *(short *)(squad + 0x40) - 1 != NONE) grenade = *(short *)(squad + 0x40) - 1;
					function_1e04a0(primary, character_index, unit_index, secondary, grenade);
					actor_index = function_1e0160(character_index, squad_index, unit_index, flag);
				}
			}
			if (perception_index != NONE)
				actor_index = function_1e02f0(character_index, squad_index, NONE, perception_index, flag);
			if (actor_index != NONE)
			{
				s_actor_view *actor = actor_get(actor_index);
				if (data[0x1c] & 1) actor->unknown086 = 0;
				if (*(real *)(data + 0x38) > 0.0f)
				{
					point3f position;
					function_210850((s_type_c3b527 const *)(data + 4), &position);
					vector3f direction;
					direction.i = (real)(cos(*(real *)(data + 0x14)) * cos(*(real *)(data + 0x18)));
					direction.j = (real)(sin(*(real *)(data + 0x14)) * cos(*(real *)(data + 0x18)));
					direction.k = (real)sin(*(real *)(data + 0x18));
					function_1f34b0(actor_index, &position, &direction, *(real *)(data + 0x38), NONE);
				}
				if (actor->unknown018 != NONE)
				{
					switch (*(short *)(data + 0x3e))
					{
					case 2:
					{
						byte *movement = (byte *)function_1e4a50(actor->unknown054);
						if (movement && (*movement & 0x20))
						{
							byte request[0x20];
							*(long *)request = 0x2c;
							request[4] = true;
							function_e6900(actor->unknown018, (s_unit_request *)request);
						}
						break;
					}
					case 1:
					{
						vector3f forward;
						function_b9fc0(actor->unknown018, &forward, NULL);
						forward.k = 0.0f;
						if (function_30bf0(&forward) > 0.0f)
						{
							byte request[0x20];
							*(long *)request = 0x22;
							function_b9dd0(actor->unknown018, (point3f *)(request + 4));
							*(real *)(request + 0x10) = forward.i * -1.0f;
							*(real *)(request + 0x14) = forward.j * -1.0f;
							request[0x18] = true;
							function_e6900(actor->unknown018, (s_unit_request *)request);
						}
						break;
					}
					}
				}
				if (actor->unknown018 != NONE)
				{
					long weapon = function_cbd50(actor->unknown018, ai_object_get(actor->unknown018)->current_weapon);
					if (weapon != NONE &&
						*(long *)(g_4e3b44[ai_object_get(weapon)->definition_index & 0xffff].bytes + 0x2f4) != NONE)
						actor->unknown22a = true;
				}
				if (actor->unknown018 != NONE && (data[0x1c] & 0x10))
					function_b9c60(actor->unknown018, true);
				function_a7b30(unit_index);
			}
			else
			{
				if (unit_index != NONE) function_b8540(unit_index);
				else if (perception_index != NONE) swarm_delete(perception_index);
			}
		}
	}
	return actor_index;
}

// @retail 0x1e04a0
void function_1e04a0(long primary_tag, long character_index, long unit_index, long secondary_tag, short grenade_type)
{
	real *limits = (real *)function_1e4a10(character_index);
	if (limits)
	{
		short difficulty = g_4e6948->state == 1 ? g_4e6948->difficulty : (short)1;
		real body, shield;
		switch (difficulty)
		{
		case 3:
			body = limits[3];
			shield = limits[4];
			if (body <= 0.0f && shield <= 0.0f)
			{
				body = limits[1];
				shield = limits[2];
			}
			break;
		case 2:
			if (limits[3] <= 0.0f && limits[4] <= 0.0f)
			{
				body = limits[1];
				shield = limits[2];
			}
			else
			{
				body = (limits[1] + limits[3]) * 0.5f;
				shield = (limits[4] + limits[2]) * 0.5f;
			}
			break;
		default:
			body = limits[1];
			shield = limits[2];
			break;
		}
		if (g_4e6948->state == 1 && g_4f55e8)
		{
			body *= 2.0f;
			shield *= 2.0f;
		}
		if (body > 0.0f || shield > 0.0f)
			function_d5c90(unit_index, &body, &shield);
	}
	byte placement[0xc4];
	if (primary_tag != NONE)
	{
		function_ccff0(unit_index);
		function_b7930(placement, primary_tag, unit_index, 0);
		long weapon = function_b7b40(placement);
		if (weapon != NONE && !function_cd0c0(unit_index, weapon, 1))
			function_b8540(weapon);
	}
	if (secondary_tag != NONE)
	{
		function_b7930(placement, secondary_tag, unit_index, 0);
		long weapon = function_b7b40(placement);
		if (weapon != NONE)
		{
			byte *settings = (byte *)function_1e4990(character_index);
			if (!((settings[0] & 4) && function_cd0c0(unit_index, weapon, 5)) &&
				!function_cd0c0(unit_index, weapon, 1))
				function_b8540(weapon);
		}
	}
	if (grenade_type != NONE)
	{
		byte *settings = (byte *)character_grenade_settings_get(character_index, grenade_type);
		if (settings)
		{
			short lower = *(short *)(settings + 0x34);
			short upper = (short)(*(short *)(settings + 0x36) + 1);
			long count = ((random_next(&g_4e7408->unknown0) * (upper - lower)) >> 16) + lower;
			function_cccd0(unit_index, grenade_type, count);
		}
	}
}

bool __stdcall function_25d020(long actor_index, long object_index, long type,
	long prop_index, long unknown, long reference_index);

extern long g_46fc80;
void function_1a6f70(long actor_index);
void function_1e3790(long actor_index);
void function_262ba0(long actor_index);
void function_204ca0(long actor_index);
void __stdcall function_26dde0(long actor_index);
void function_266640(long actor_index);
void function_267c50(long actor_index);
void function_1e36d0(long actor_index);
void function_258660(long actor_index);
void __stdcall function_1a7cc0(long actor_index);
void actor_behavior_current_update44(long actor_index);
void function_1e3860(long actor_index);
void actor_behavior_current_update48(long actor_index);
void __stdcall swarm_update(long actor_index);
void function_25a380(long actor_index);
void function_1f38c0(long actor_index);
void function_298370(long actor_index);
void __stdcall function_1fc7e0(long actor_index);
void function_1e4390(long actor_index);
void function_2959c0();
void function_1e2a90(long actor_index);
bool function_1e35f0(long actor_index);
void function_1e3b60(long actor_index);

// score 25 (was 25; 26 before round 183; m3 lane 8 r220 at the end): round 183 (m3 lane 6, plain) enabled 0x1f38c0's written body (#581's last named double, in
// 0x1f9e70, became a PIN_126660 clamp), so its call now passes the actor in EAX as retail. Left: retail passes the actor index
// to function_262ba0 in EAX, ours pushes it, because 0x262ba0's body keeps it as a stack argument.
// Earlier at 26: retail passes the actor index to function_262ba0 and to
// function_1f38c0 in EAX; our build passes the first on the stack and the
// second in ECX, because those two callees' argument registers are fixed in
// their own translation units.
// inline/noinline callee declaration 26; noinline declaration 26;
// unsigned callee input 26; inline unsigned callee declaration 26;
// unsigned caller input 26; inline caller 26; inline depth two 26; depth three 26.
// Round 41: the written 0x1f38c0 and 0x1f6090 bodies enabled 90 (a frame slot; 0x1e2f50
// and 0x1c83c0 stop matching); in 0x262ba0, which spills the actor because a loop bool
// takes EBX: 0x2641c0 inlinable 26 (0x264210 lost), plain maximum word 26, call result
// only clearing the sample flag 26, sample/update flags at the loop top 26.
// Round 21 (m3 lane 2, fast): in 0x262ba0 the `update` bool takes EBX (the only callee-saved
// byte register) across the 0x2640c0/0x2641c0 calls, so the actor stays a stack parameter; retail
// keeps the three flags in stack bytes. Tried there: sample/update as two assignments 26 (0x262ba0
// 424), declared after the node call 26, update declared first 26 (422), sampled_one before
// maximum 26, the update test nested 26.
// Round 58 (fast): the global store before the actor lookup 26; the swarm field in a local 26; the
// actor test as a bool local 26; the clear through a pointer to +0x41c 34; the arms swapped 40.
// Round 129: callee-side inline declaration 26; const actor/reset pointer/both 26/26/26;
// const actor_index 26; active_index for the two mismatched calls, every call, or the first three 26/26/26.
// Round 46 (fast, all in 0x262ba0): volatile sample/update flags (diagnostic, reverted) 26 (0x262ba0 424,
// frame 0xa0, but `index` then takes EBX and the actor is still re-read from its stack slot: our loop keeps
// the actor pointer in EDI where retail spills it); the loop's actor fields through fresh actor lookups 26
// (457); plain unqualified word maximum re-measured 26 (429 at 1616 bytes); the current-target test as one named
// bool 26 (438); the list head read through the held actor pointer 26 (442, 1616 bytes); the sample/update
// flags declared before the prior state 26 (412, same code).
// Round 69 (m3 lane 14, fast, all in 0x262ba0, which loads the actor into EBX at entry but hands EBX to a loop byte flag and
// re-reads the actor from its stack home 12 times): `maximum` as a plain word 26 (429 at 1616 bytes); sample/update declared
// at function scope 26 (412); the 0x2641c0 result in its own bool 26 (412); old_state short 26 (413); the actor pointer
// declared then assigned 26 (412).
// Round 143 (m3 lane 8, fast with 0x262ba0, which reads 412 as control): 0x2641c0's noinline declaration dropped, so
// 0x262ba0 inlines it as retail does: 26 (0x262ba0 497 at 1688 bytes; 0x264210 inlines it too and loses its match; its
// five other callers stay matched); on that, 0x262ba0's update flag as long 26 (495), sample/update at function scope 26
// (497), maximum a plain word 26 (497), sampled_one as long 26 (496). The actor stays a stack argument in every form.
// Round 78 (m3 lane 13, fast): in 0x262ba0 the case-2 and completion view lookups through the existing 0x25d740
// (retail's NONE test, NULL test and +0x70 there) 26 (0x262ba0 413, inlined at both sites); 0x1f38c0's real body
// enabled alone (0x1f6090 as a stdcall stub) 90: LTCG pads the callers by four bytes (`push ecx` here, in 0x1c83c0 38
// and 0x137fe0 80; 0x1e2f50 2), which is #581; with 0x29bab0's distance as `real` 90. Bisect (diagnostics, reverted):
// the padding comes from two named doubles below 0x1f38c0, 0x29bab0's `double local_27` and 0x1f9e70's `double dot`
// (through 0x29bab0's call; a static copy of 0x1f9e70 pads with `double dot`, not with `real dot`). With both gone 25
// (`mov eax, ebx` before the 0x1f38c0 call, as retail) and 0x1c83c0, 0x1e2f50 and 0x137fe0 match. Cutting the 0x29cbb0,
// 0x29ab90 or 0x296580 calls instead leaves 90. 0x1f38c0's own frame stays 0x1c (lowest slot unused) either way.
// In 0x262ba0 (fast): case 2's distance through the existing vector2d_from_points2d and dot_product2d gives retail's
// block exactly (y first, the dead `add eax, 4`) but 26 here, 0x262ba0 425 at 1624 bytes (masked aligned 218); with the
// 0x25d740 lookups too 26 (417, masked 219).
// BLOCKED-BY 0x262ba0 (stacked actor) and 0x1f38c0 (stub until #581 is solved: 0x1f9e70's named double, in
// src/unknown_1f5560.cpp, and 0x29bab0's local_27).
// Round 92 (m3 lane 11, fast, in 0x262ba0 with 0x263210/0x264330/0x264b50/0x264210): case 3's limit as one conditional
// 26 (0x262ba0 412, other code); case 3's decrement exit as `if (>= 0) break; goto release_tracking;` 26 (433, 1616 B, frame
// 0xa0); the loop-tail state through the typed `->unknown68` field 26 (412, same code); case 4's arms the other way round 26
// (443, 1644 B); sample/update declared after the 0x263670 call 26 (412, other code). The #581 route stays closed: the two
// named doubles as `real` raise 0x29bab0 (715 -> 750) and 0x1f9e70 (137 -> 302), per their notes.
// M3 lane 10 r100 (fast, with 0x262ba0, 0x263210, 0x264210, 0x2641c0, their five other callers and 0x1e2570; 26 here in
// every form): the stacked actor needs 0x2641c0 inlined in 0x262ba0 (retail), which its noinline declaration stops because
// 0x264210 would inline it too. New on that decision: 0x264210 moved beside 0x264330 (the other file, same flags) with the
// noinline declaration dropped still inlines it (0x264210 114 at 139 bytes, 0x262ba0 497, 0x1e2570 161), the move alone
// changes nothing; 0x2641c0's copy as an aggregate assignment, its two tests nested, an explicit else arm, a named source
// pointer: 0x2641c0 still matches and 0x264210 still inlines it (114) each; the two actor fields in named locals 0x2641c0 2,
// 0x264210 116. Diagnostics: an extra statement in 0x264210 does not stop the inline (139 at 154 bytes), nor does hosting
// 0x264210 in a file without /arch:SSE (114); a heavier 0x2641c0 does (its copy as a 14-pass loop: 0x264210 stays a call at
// 68 bytes while 0x262ba0 still inlines it, 489 at 1684 bytes), so the decision follows the callee's size at a
// non-loop site, not the caller, the file or the flags. Needed: a 0x2641c0 that compiles to retail's 78 bytes but
// weighs more to the inliner. Still BLOCKED-BY 0x262ba0 and 0x1f38c0.
// M3 lane 12 r123 (fast; 26 in every form): only two instructions differ (the 0x262ba0 call's `push ebx` for retail's
// `mov eax, ebx`, the stub call's ECX for EAX); the one-byte shorter push shifts every later call. 0x2641c0 without its
// noinline declaration, reading the actor through actor_get at each use: 0x2641c0 20, 0x264210 still inlines it (113,
// 138 B), 0x262ba0 475; the same with its arms inverted (copy first): 0x2641c0 matches, 0x264210 114, 0x262ba0 497. In
// 0x262ba0 a per-iteration actor pointer 471 (1648 B), that with `update` as long 479. #581 re-measured: the written
// 0x1f38c0 enabled with a stdcall 0x1f6090 stub gives 90 here (274 B), 0x1c83c0 38, 0x137fe0 80, as in round 78.
// Round 183 (m3 lane 6): 0x1f38c0 enabled with 0x1f9e70's named double still in place 90 (274 bytes; 0x1e2f50 lost, as
// round 78); with 0x1f9e70's clamp through PIN_126660 25 (kept). In 0x262ba0 (fast, 25 here each): `update` as the named sampling
// condition with `sample = update` 430 there (1616 bytes, frame 0xa0, the actor index still loaded from the stack into
// EDI); a __forceinline declaration of 0x2641c0 beside 0x262ba0 (its noinline kept in its own file) 412 (same code); the
// saved state as an unsigned word 413; the named condition with `update` long 449 (1600 bytes); the named condition with
// `!sampled_one` tested last 454 (1600 bytes). BLOCKED-BY 0x262ba0 (stacked actor).
// b13M (11-17) walk against retail, fast build on r846: every statement matches 0x1e34e0 (269 bytes): the actor lookup,
// the `g_46fc80` store before the `actor[6]` test (retail 0x1e3503, ebx), the call order, the 0x90-byte clear (retail
// 0x1e355b `rep stosd` of 0x24 dwords) with the two NONE stores through the second lookup (0x1e3561, 0x1e3567), the
// `actor[7]` and `[actor + 0x1c]` swarm tests (0x1e358e, 0x1e3596), and the esi-held NONE reused for the last
// `g_46fc80` store on both swarm/non-swarm exits (0x1e35a3, 0x1e35d5). Register arguments load as retail: EAX for
// 0x1a6f70, 0x1e3790, 0x1e36d0, 0x1e3860, 0x1f3190, 0x1f38c0, 0x298370 and 0x1e4390; EDX for the two
// actor_behavior_current_update calls (0x1e3579, 0x1e3587); 0x204ca0 reads EBX itself, as ours compiles it. The only
// real difference is 0x262ba0's argument (retail 0x1e3520 `mov eax, ebx`, ours `push ebx`): retail's 0x262ba0 takes
// the index in EAX (0x262ba7 `mov ebx, eax`), ours keeps a stack parameter, so nothing in this caller can change it;
// the other `!!` lines are call targets of the reduced image. No new form tried here; the fix is in 0x262ba0's body
// (BLOCKED-BY above).
// M3 lane 14 r120 (fast with 0x262ba0, control 412 there; 25 here in every form): in 0x262ba0 the actor pointer
// `const` 412 (same code); the entry test through a fresh lookup with the pointer fetched after the two entry calls
// 423; the list head read through the held pointer 442 (1616 B); the sampled flag declared after the first call
// 413; the prop loop as `for (long index = head; index != NONE; index = next)` 453 (1600 B, retail's frame 0xa0,
// first difference +0x6). The actor index stays a stack argument in each. Still BLOCKED-BY 0x262ba0.
// Round 642 forms: layout-derived clear extent 25, typed reset span and sentinels 25,
// byte-distance reset extent 25, typed dword sentinel 25, unsigned child test 25,
// typed prefix with child count > 0 at 26, const typed update view 25, scoped
// layout-derived reset 25, callee __cdecl declaration and definition 71.
// NOT kept: the call still pushes the actor index. The __cdecl form also adds caller cleanup.
// M3 lane 2 r115 (fast with 0x262ba0; 25 unless said; this body unchanged): this function MATCHES as it stands once
// 0x262ba0 takes the actor index in EAX, which needs 0x262ba0 never to read the argument's stack home again. Three
// things there each force such reads: our link expands 0x25c820 inline at its release site (retail calls it; the
// expanded 0x25c780 call takes the prop index in EBX), the `update` byte takes BL, and the prop index is promoted to
// a register (retail keeps it in the iterator's cell). Diagnostics in 0x262ba0, reverted at once: the walk form with the
// iterator and the update flag kept in memory and the 0x25c820 call kept out of line gives MATCH here (0x262ba0 545
// at 1496 B); any two of the three without the third 25 (see 0x262ba0's note for the forms and counts).
// BLOCKED-BY 0x262ba0 (0x25c820 expanded inline there; iterator and flag homes).
// M3 lane 11 r137 (fast with 0x262ba0, 0x263210, 0x265680, 0x264330, 0x26be00, 0x26be30; 25 here in every form; 0x262ba0
// control 404 at 1624 B): in 0x262ba0, the walk through the existing 0x26be00/0x26be30 re-measured on today's body 443 at
// 1616 B (aligned 301 against the control's 317); the three release gotos as a `release` flag tested after the switch 442
// (1644 B: 0x25c820 is still expanded at that single site, 35 calls against retail's 34); the walk with that flag 445; the
// walk with sample/update declared ahead of the loop 443 (same code); the walk reading `iterator.index` at every use 443
// (same code). Diagnostic, restored: 0x2641c0's noinline declaration dropped 509 (1696 B; 0x25c820 still expanded and one
// of the four 0x25c230 calls merged; 0x264210 114). Still BLOCKED-BY 0x262ba0.
// M3 lane 5 r217 (fast with 0x262ba0, 0x2641c0, 0x264210, 0x1be120, 0x1fba10, 0x25c230, 0x25d020, 0x265680; 25 here in
// every form; 0x262ba0's file was another lane's this round, so nothing there was tried): 0x2641c0's noinline
// declaration dropped: 0x262ba0 509 (1696 B, expanded there as retail), 0x264210 114 (139 B), and the five other
// callers keep the call and their match, so the one site our link expands against retail is 0x264210's unconditional
// call. With the declaration dropped: two dead constant locals in 0x2641c0 114 there; eight dead computed locals 114;
// the swarm flag, swarm index and sample block through three forceinline accessors 114 (0x2641c0 still matches): the
// decision does not follow the callee's statement count. 0x264210 as an early return 114; its result in a named bool
// 114; its position pointer named ahead of the call 114. Listing with 0x2641c0 expanded in 0x262ba0: the release label
// still expands 0x25c820 while case 1's arm calls it, so that expansion is not a budget effect of the missing
// 0x2641c0 expansion. Lead for 0x262ba0: only the label that three gotos reach is expanded; the two release calls
// written in each failing arm (no label) would make each site as cold as case 1's, which stays a call.
// M3 lane 12 r162 (fast with 0x262ba0, control 404; 25 here in every form): in 0x262ba0 `update && sample` in the 0x264b50
// test 402 (1620 B); `update` as a short 408 (1628 B); `update` read through a const reference at that test 404 (same
// code); case 1's 0x25c820 call jumping to the release block's call (one call site) with a short `old_state` 452 (1600 B,
// frame 0xa0); that with `update && sample` 431 at retail's 1616 B. The actor index stays a stack argument in each.
// Still BLOCKED-BY 0x262ba0.
// M3 lane 5 r223 (fast with 0x262ba0, 0x263210; 25 here in every form; 0x262ba0 control 404 at 1624 B; 0x2641c0's
// noinline declaration is again in another lane's file): in 0x262ba0, retail's case code order 0/4/2/1/3 with the release
// block as the switch's last labelled arm (no tracking_complete goto) 412 (1628 B); that with case 1's 0x25c820 call
// going to the release block's call 436 at 1616 B (frame 0xa0 as retail, actor index still stacked); that with a short
// old state 440 (1620 B); the walk through 0x26be00/0x26be30 with the first form 447 (1620 B), with the second 442
// (1616 B; walk alone 443). Still BLOCKED-BY 0x262ba0 (0x2641c0's expansion).
// M3 lane 2 r129 (h2m fast with 0x262ba0, 0x25c820, 0x25c780 and 0x25c820's three inlining callers; 0x262ba0 control 404 at
// 1624 B with 35 calls against retail's 34; 0x262ba0's and 0x2641c0's files were other lanes' this round, so nothing there):
// 0x25c820 reading the datum through prop_ref_get at each use 25 (0x25c820 25 at 69 B: the lookup is redone after the
// 0x25c780 call; 0x262ba0 423); diagnostic, a second test nested around 0x25c820's 0x25c780 call 25 (0x262ba0 423, still 35
// calls: more written depth in the callee does not stop the release-site expansion); here the not-active case as an early
// return storing NONE 75; the `g_46fc80` store ahead of the actor lookup 25 (same code); the clear and the two NONE stores
// through a fresh actor_get each 69 (276 B). BLOCKED-BY 0x262ba0 (stacked actor).
// M3 lane 5 r227 (h2m fast with 0x262ba0, control 404 at 1624 B; 25 here in every form; 0x2641c0's noinline declaration
// is in another lane's file again, so all five in 0x262ba0): the walk through 0x26be00/0x26be30 with the iterator's
// index read at every use and `update` long 427 (1616 B: the index takes EBX, a zero constant EDI and the long flag a
// stack cell); that with case 1's 0x25c820 call jumping to the release block's call 442; main's body with `update` long
// and that single call 436 (1616 B); the first form with `sampled_one` long 435 (1624 B); main's body with `sample` and
// `update` long and the single call 437 (1616 B). Still BLOCKED-BY 0x2641c0's expansion into 0x262ba0.
// M3 lane 8 r220 (h2m fast with 0x262ba0, 0x264210, 0x2641c0, 0x263210 and 0x2641c0's five other callers; 25 here in
// every form; both 0x262ba0's file and 0x2641c0's declaration file were free): 0x2641c0's noinline declaration dropped
// re-measured 0x262ba0 509 (1696 B), 0x264210 114 (139 B); with that, 0x264210 defined ahead of 0x2641c0 in its file
// (diagnostic: the inline decision does not follow source order) 509 / 114; in 0x262ba0 on that inline base, the sampler
// as `if (!sampler(...)) sample = false; else if (update && ...) 0x264b50(...)` (retail stores the flag only on the
// failed path) 504 (1700 B); that with the walk through 0x26be00/0x26be30 and `iterator.index` at each use 523 (1692 B,
// frame 0xa0 and the {index, next} cells at 0x14/0x18 as retail); that with case 1's 0x25c820 call jumping to the release
// block's call 495 (1672 B, one 0x25c820 call); that with `update` long 499 (1676 B). In each the update flag keeps EBX
// (a byte, then the long) and the actor index arrives in EDI from the stack and is re-read from its home after the
// inlined copy's `rep movsd` takes EDI. All restored. Still BLOCKED-BY 0x262ba0 (update flag in EBX).
// M3 lane 13 r142 (h2m fast with 0x262ba0; 25 in every form; both 0x262ba0's file and 0x2641c0's were free): in
// 0x262ba0 the release calls moved to case 3's underflow test (retail's order) 404 there (same code, 0x25c820 still
// expanded); the three flags grouped in one local aggregate (diagnostic) 394 there at retail's frame, but `update` still
// takes BL; `update` long 404; the sampler's result tested with the store only on its failed path 460, with `update` long
// 454. The actor index stays a stack argument in each. Still BLOCKED-BY 0x262ba0.
// M3 lane 14 r142 (h2m fast with 0x262ba0, control 404 at 1624 B; 25 here in every form; 0x2641c0's noinline declaration
// is in another lane's file again): in 0x262ba0, the old state a `short` read after the flag declarations 404 (same code);
// the sampling threshold read through a fresh actor lookup 452 (1636 B); `sample = update = sampled_one = true;` ahead of
// the field clear 405; the node and byte-view pointers `*const` 404 (same code); `update` typed `byte` 404 (same code).
// Still BLOCKED-BY 0x262ba0 (0x2641c0's expansion keeps retail's actor index in EBX).
// M3 lane 11 r154 (h2m fast with 0x262ba0, control 404; 25 here in every form): diagnostic, 0x2641c0's noinline
// declaration dropped (reverted): 0x262ba0 509 at 1696 B with 34 calls as retail, but our link still expands 0x25c820 at
// the release label (its 0x25c780 call takes the prop index in EBX) and merges one 0x25c230 call, 0x264210 114 (139 B),
// 0x265680 stays matched. In 0x262ba0: the sampled arm's flags as `sample = true; update = true;` 404, with the two flags
// in separate declarations 404; `motion` and `context` declared at function scope 404 (same code each); the release
// calls written in each failing arm (no label, `break` after each) 488 (1680 B), that with the noinline declaration
// dropped 570 (1744 B: the per-arm sites do not leave 0x25c820 called once 0x2641c0 is expanded either).
// M3 lane 13 r143 (h2m fast with 0x262ba0, 0x263210, 0x264330, 0x265680; 25 here in every form): five forms in
// 0x262ba0 (listed in its note: a second prop lookup for the byte view 438 there, the release pair through a
// forceinline helper 404, the flags declared ahead of the lookup 404, `update` declared after the 0x263670 call 405,
// `index` at function scope 404); the actor index stays a stack argument in each. Still BLOCKED-BY 0x262ba0.
// M3 lane 3 r298 (h2m fast with 0x262ba0, control 404 at 1624 B; 25 here in every form; 0x2641c0's noinline declaration
// is in another lane's file again): five forms in 0x262ba0 (listed in its note: char flags, a const prop index, the
// 0x25d610 test nested under `sample && update`, the prop walk as a guarded do-while 464, the sample counter through a
// `short &`); the actor index stays a stack argument in each. Still BLOCKED-BY 0x262ba0.
// M3 lane 6 r232 (h2m fast with 0x262ba0, 0x263210, 0x264330, 0x265680; 25 here in every form): the plain listing's only real
// difference is the 0x262ba0 call (`push ebx` for retail's `mov eax, ebx`); the later rows are operands shifted by that byte. In
// 0x262ba0: sample/update at function scope 404, `short old_state` 404, the flags declared `update, sample` 402 (1620 B), a const
// actor parameter 404, sampled_one declared ahead of maximum 404; the actor stays a stack parameter in each. Still BLOCKED-BY 0x262ba0.
// M3 lane 3 r300 (h2m fast with 0x262ba0, 0x2641c0, 0x264210, 0x265680, 0x263210 and 0x264330; 25 here in every form):
// diagnostic, 0x2641c0's noinline declaration dropped: 0x262ba0 509 (1696 B), this 25, 0x264210 114 (139 B); reverted. In
// 0x262ba0 (404 each, same code): a `short volatile` maximum, `short old_state`, `long const index`, the node pointer and its
// byte view declared the other way round, the state cases in numeric order. Still BLOCKED-BY 0x262ba0.
// M3 lane 16 r182 (h2m fast with 0x262ba0, control 404 at 1624 B; 25 here in every form): in 0x262ba0, `update` typed
// `short` 408 (1628 B), with integer stores 408; `sampled_one` typed `long` 408 (1628 B); the update test nested under
// `if (sample)` after the sampler 404 (same code); the actor pointer `byte *const` 404 (same code). Reading: retail's loop
// is top-tested (the walk test at the loop head, `mov edi, edi` aligned) with sample/update/sampled_one in stack bytes
// 0x11/0x12/0x13 and the actor index in EBX throughout; ours is rotated and keeps sample in BL, so the actor index is
// spilled in the loop and LTCG keeps it a stack argument. Still BLOCKED-BY 0x262ba0.
// M3 lane 16 r183 (h2m fast with 0x262ba0, control 404; 25 here in every form): in 0x262ba0 the context record declared
// ahead of the motion record, the two flags declared after the 0x263670 call, the prior state read ahead of the next
// link, case 1's tracking pointer in its own block, the prior state as a `word` at both uses: 404 each (same code).
// Retail expands 0x2641c0 inside 0x262ba0 and calls it elsewhere; its noinline declaration sat in a file held by another
// lane this round. Still BLOCKED-BY 0x262ba0 (and through it 0x2641c0).
// M3 lane 4 r257 (h2m fast with 0x262ba0, 0x263210, 0x264330, 0x265680, 0x26be00 and 0x26be30; 25 here in every
// form; 0x262ba0 control 404 at 1624 B, aligned rows 209). Measured ranking in 0x262ba0: the node 634, the prop index
// 118, the update flag 30, the actor index 17 (eighteen references, but live and unreferenced across 62 blocks);
// the update flag takes EBX, the last callee-saved register, and the actor index is left in its stack home. The
// loop-top block touches eleven values, so the update flag's clear there counts 44 of its 76. Retail's loop head is the
// existing walk (0x26be00 / 0x26be30) expanded inline: the next link and the index live in two stack cells and the
// three flags in stack bytes. That walk form re-measured: 443 there at retail's 1616 B and frame, aligned rows
// 209 -> 187; in it the prop index takes EBX (36), the update flag 26, the actor index 14. Diagnostic (forced
// ranking, not source): with the actor index ranked first in either body it gets a callee-saved register but is
// still loaded from its stack home (469 / 472 there), so its weight alone does not make it a register argument.
// On the walk form: a `short` prior state 443 (same code); the actor looked up again at each use in the loop
// 466 (1648 B); a plain `short` maximum 446 (1620 B); the release pair written at case 2's failing test 442; the
// two flags declared after the 0x263670 call 443 (same code). Retail expands 0x2641c0 here; its noinline
// declaration sits in a file another lane held this round. Still BLOCKED-BY 0x262ba0 (and through it 0x2641c0).
// M3 lane 7 r227 (fast with 0x262ba0, 0x263210, 0x264330 and 0x265680; 25 here in every form): in 0x262ba0, the
// case-3, case-2 and completion view pointers each declared in its own block (no function-scope view) 404 (same code);
// that with the walk through the existing 0x26be00/0x26be30 443 (1616 B). Readings: forcing the actor index's
// colouring priority in 0x262ba0 (73 forced decisions, diagnostic) fixes its frame (0xa0) at best but never makes it a
// register argument; in a plain compile of 0x262ba0 (no link-time code generation) the actor index sits in EDI and is
// re-read from its stack home six times (EDI goes to the view pointers), and none of the forms above changes that
// count. Retail keeps the loop index in a stack cell (the walk's iterator) and the actor index in EBX. Still
// BLOCKED-BY 0x262ba0.
// M3 lane 7 r228 (fast with 0x262ba0; 25 here in every form; 0x262ba0 control 404 at 1624 B). Ranking in 0x262ba0:
// the actor index 17 (references +332, live and unreferenced over 62 blocks -315) against the update flag's 30 (its
// clear in the eleven-value loop-top block counts 44), so the flag takes EBX, the only callee-saved byte register.
// Retail's loop is the existing 0x26be00/0x26be30 walk with the iterator's index and next in stack cells re-read at
// each use; written that way (443 at 1616 B) the iterator's index is scalar-replaced and takes EBX first (36; the flag
// 26, the actor index 14). In 0x262ba0: the two flags assigned in each arm of the sampling test instead of at their
// declaration 428 (1624 B), on the walk 442; on the walk the flags declared at function scope 442; the actor fetched
// once per iteration for the loop's reads 463 (1644 B); the 0x264b50 guard testing `update` first 435. Still
// BLOCKED-BY 0x262ba0.
// M3 lane 2 r151 (fast screen with 0x262ba0; 25 here in every form, the actor index still pushed for 0x262ba0): in
// 0x262ba0, the 0x2641c0 call written out as its body (diagnostic) 509 there; the update flag computed from the sampling
// test after the 0x263670 call 453; both flags declared after that call 404; the parameter copied into a local at entry
// 404; both flags at function scope, cleared at the loop top, 402. A first-pass (all-stack) compile of 0x262ba0 holds the
// actor index in EDI but reloads it from its home five times after EDI goes to the view pointers, so link-time code
// generation keeps it a stack argument. Still BLOCKED-BY 0x262ba0.
// M3 lane 8 r239 (h2m fast with 0x262ba0, 0x263210, 0x264330, 0x265680; 25 here in every form): in 0x262ba0 (forms
// and counts in its note) an all-stack compile-only screen that reads the actor index from its home once (the update
// flag at function scope, cleared after its use) still leaves it a stack argument here (0x262ba0 431); a nested
// 0x264b50 test 404, `actor[0x48] != 0` 404, the existing prop walk 446 and that with the function-scope flag 447.
// Still BLOCKED-BY 0x262ba0 (0x2641c0's expansion; its noinline declaration is in another lane's file this round).
// M3 lane 4 r263 (h2m fast with 0x262ba0, 0x263210, 0x264330, 0x265680 and 0x264210; 25 here in every form). In
// 0x262ba0 with 0x2641c0's noinline declaration dropped (diagnostic: 0x264210 then 114 at 139 B): `sample` and `update`
// declared bare at function scope and set false at the loop top 512 there (1696 B); `sampled_one` replaced by the
// sampled prop's index (NONE until set) 505 (1688 B), and without the expansion 439 (1616 B, against 404); case 1's
// 0x25c820 call jumping to the release pair's own 0x25c820 call 461 (1660 B); the 0x264b50 guard nested under
// `if (sample)` 509. The actor index stays a stack argument in each. Still BLOCKED-BY 0x262ba0.
// M3 lane 15 r150 (h2m fast with 0x262ba0, 0x263210, 0x264330, 0x265680; 25 here in every form; 0x262ba0 control 404).
// In 0x262ba0: the tracked-prop tests written field first (three sites) 406; the prior state read ahead of the next link
// 404 (same code); the prior state read after the 0x263670 call 434 (1620 B); the sampling test with the actor's sampling
// flag tested first 429; the tail reading a fresh actor lookup after the walk 421 (1632 B). The actor index stays a stack
// argument in each. Still BLOCKED-BY 0x262ba0 (and through it 0x2641c0's noinline declaration, in another lane's file
// this round).
// M3 lane 4 r267 (fast screen with 0x262ba0, 0x263210, 0x264330, 0x265680; 25 here in every form). In 0x262ba0, more
// actor-index references by fetching the actor again: the loop's three tracked-prop reads 476 there (1652 B), every
// actor read in the loop 473 (1648 B), every actor read in the tail 501 (1696 B), both 530 (1708 B), both with the
// update flag at function scope cleared after its use 531. The actor index stays a stack argument in each. Still
// BLOCKED-BY 0x262ba0 (and through it 0x2641c0's noinline declaration, in another lane's file this round).
// M3 lane 5 r255 (fast screen with 0x262ba0, 0x263210, 0x264210, 0x264330, 0x265680; 25 here in every form; 0x262ba0
// control 404 at 1624 B). Reading: our link expands 0x25c820 at 0x262ba0's release label (its 0x25c780 call takes the prop
// index in EBX) and calls it at case 1; retail calls it once, case 1 loading the index and jumping into the release
// label's call. Diagnostic, restored: the release label's 0x25c820 call kept out of line 450 there (1580 B), the actor index
// then held in EDI at entry but re-read from its home five times (the loop index takes EBX). Forms in 0x262ba0: the
// maximum as a plain `long` (no volatile) 432 (1620 B); the three inline-depth pragmas around 0x25d700 dropped 613
// (1784 B: 0x25d700 expands at all three sites); the sampling call written in 0x263210's own form (actor offset,
// 0x28fa60 or the copy) 503 (1704 B); the first prop index read through the named actor field 404 (same code). Still
// BLOCKED-BY 0x262ba0.
// M3 lane 15 r156 (h2m fast with 0x262ba0, 0x263210, 0x264330, 0x265680; 25 here in every form; 0x262ba0 control 404 at
// 1624 B). In 0x262ba0: `sample` and `update` as two declarations 404; the sampling arm setting `update` then `sample`
// in two statements 404; the motion and context records declared at the loop body's top 404; the prior state read after
// the flag declarations 404; the next link read after the prior state 404 (all the same code). Still BLOCKED-BY 0x262ba0
// (0x2641c0's expansion; its noinline declaration is in another lane's file this round).
// M3 lane 15 r157 (fast screen with 0x262ba0, 0x263210, 0x264330, 0x265680, 0x2641c0, 0x264210; 25 here in every form;
// 0x262ba0 control 404): in 0x262ba0 a named tail index 409 (1616 B), a one-exit tail 421, typed node fields 404, the
// named tail index with case 1 jumping to the release call 460; diagnostic, 0x264210 in an /Ob1 file with 0x2641c0's
// noinline declaration dropped 509 there (0x264210 still expands it, 114). Retail calls 0x25c820 at the release block
// (case 1's call tail-merged into it) where our link expands it, so the actor index stays a stack argument: BLOCKED-BY
// 0x262ba0 (the link's inlining limit at 0x25c820's release site).
// M3 lane 14 r168 (h2m fast with 0x262ba0, control 404 at 1624 B; 25 here in every form): in 0x262ba0, the loop tail's
// 0x25d690 test on the held node instead of a fresh datum lookup 430 there (1616 B, retail's length, but retail does
// look the datum up again there, so not a lead); the tail's state test written first 404 (same code); the release
// pair in its own braces 404 (same code). The actor index stays a stack argument in each. Still BLOCKED-BY 0x262ba0.
// M3 lane 13 r171 (fast screen with 0x262ba0, 0x263210, 0x264210, 0x264330, 0x265680; 25 here in every form; 0x262ba0
// control 404 at 1624 B). Retail's 0x262ba0 holds the actor index in EBX from its entry and has 0x2641c0's body expanded
// (no call there). Forms: 0x2641c0's existing noinline declaration dropped (measured, put back) 25 here, 0x262ba0 509
// (1696 B), and the matched 0x264210 lost (114 at 139 B: it expands there too); in 0x262ba0 the three sampling flags in
// one chained store 405, the counter reset ahead of the flag stores re-measured 405, main's volatile maximum as a plain
// word or a plain short 432 / 432. Still BLOCKED-BY 0x262ba0.
// M3 lane 13 r173 (fast screen with 0x262ba0, 0x263210, 0x264210, 0x264330, 0x265680, 0x25c820 and 0x2641c0; 25 here in
// every form). 0x262ba0 rebuilt from retail's listing (forms and counts in its note): the retail-shaped body 557 there at
// 1728 B (aligned rows 317 -> 172); that with the release site's 0x25c820 call kept out of line (diagnostic) 462 at
// 1644 B: the three flags are then in memory as retail, but the index value takes EBX for the whole loop and the actor
// index is still pushed. A forced-ranking search on that body: with the index value ranked below 14 in the loop's pass
// (it has 64) the actor index holds EBX for its whole range and the link passes it in EAX (frame 0xa0, first difference
// +0x7), which is the call this function needs; raising the actor index's own rank does not do it. Still BLOCKED-BY
// 0x262ba0 (0x25c820 expanded at its release site; the index value outranking the actor index).
// M3 lane 2 r168 (fast screen with 0x262ba0, 0x2641c0, 0x264210 and 0x2641c0's five other callers; 25 here in every form).
// Retail's 0x262ba0 keeps all three loop flags, the next link, the maximum, the actor pointer and its offset in stack
// cells, so EBX is left to the actor index. Forms on 0x2641c0's weight to the inliner, each with its noinline declaration
// dropped (0x262ba0 / 0x264210 / 0x2641c0): a single-exit result 489 (1684 B) / 114 / 15; no read of `point` through
// its address 509 / 114 / MATCH; the swarm index read once into a local 511 / 116 / 2; the first test on the typed
// unknown007 flag 509 / 114 / MATCH. With the declaration kept, no read of `point` through its address leaves 0x262ba0 404
// and every caller matching. Still BLOCKED-BY 0x262ba0 (0x264210 expands 0x2641c0 whenever 0x262ba0 does).
// M3 lane 15 r163 (fast screen with 0x262ba0, 0x263210, 0x264330, 0x265680, 0x264210 and 0x2641c0; 25 here in every
// form; 0x262ba0 control 404 at 1624 B). In 0x262ba0: the three sampling flags as one local three-member aggregate
// 394 there at retail's 1616 B and frame (the members are scalar-replaced, the update flag still takes BL); the
// existing 0x26be00/0x26be30 walk re-measured 443 (1616 B), with the flag aggregate 441. Diagnostics (volatile locals,
// restored at once): the three flags volatile 428 (1628 B); the flags, the next link and the index all volatile 443
// (1624 B, retail's frame): the actor index is still read from its stack home in both, so keeping the loop's values in
// memory is not what makes it a register argument. Still BLOCKED-BY 0x262ba0 (0x25c820 expanded at its release site,
// 0x2641c0 called).
// M3 lane 7 r248 (fast screen with 0x262ba0, 0x263210, 0x264330 and 0x265680; 25 here in every form; 0x262ba0 control 404 at
// 1624 B). In 0x262ba0, loop values bound by reference to keep them in their own cells as retail's are: the prop index
// read through a `long const &` at every use 404; the next link through a `long &` 404; the sample and update flags
// through `bool &` 404; the update flag alone 404; all of these with the sampled-one flag as well 404 (the same code
// each: every reference folds, the update flag keeps BL and the actor index stays a stack argument). Still BLOCKED-BY
// 0x262ba0.
// M3 lane 8 r258 (fast screen with 0x262ba0, 0x25d700, 0x25c820, 0x2641c0, 0x264210 and 0x263210; 25 here unless said;
// 0x262ba0 control 404 at 1624 B). Our link expands more than retail in 0x262ba0 at three places (0x25d700 at three
// sites, held by main's inline-depth pragmas; 0x25c820 at the release label; 0x2641c0, held by its noinline
// declaration), so this round measured what decides an expansion. 0x25d700 written through the existing accessors
// (three spellings) with the pragmas dropped: 0x25d700 14 and 0x262ba0 613 at 1784 B, as with the pragmas dropped alone
// (613): the callee's spelling does not decide. Each 0x25d700 site expands on its own (the loop site alone 1676 B, the
// two after-loop sites alone 1736 B) and a minimal 0x262ba0 with one site still expands it: not the caller's size, loop
// depth or site count. Diagnostics on the build flags (reverted): `/Ob1` on this caller's file 404 (same code), with the
// pragmas dropped 613, so the caller's file does not decide either; `/Ob1` on the callee's file (the one holding
// 0x25d700 and 0x25c820) gives MATCH here (0x262ba0 608 at 1448 B, `mov ebx, eax` at its entry, the same code with or
// without the three pragmas), but 0x263210 loses (327 at 989 B: it stops expanding that file's helpers). Narrowed with
// an inline-depth pragma at single sites (diagnostic): the release label's 0x25c820 kept a call 25 (0x262ba0 450 at
// 1580 B), case 2's 0x25d740 kept a call 25 (464), the loop tail's 0x25d670 kept a call 25 (430 at 1616 B), release +
// case 2 25 (490), case 2 + tail 25 (473), release + tail MATCH here (568 at 1488 B), all three MATCH (608). Retail
// calls 0x25c820 at the release block but expands the tail lookup, so the tail call is not retail's form. On the
// release-site call (diagnostic base): the 0x26be00/0x26be30 walk 25 (497), 0x2641c0 expanded 25 (446), both 25 (431),
// both with a `short` prior state 25 (430), the `short` prior state alone 25 (451). Source form tried for the release
// call: case 1 jumping to the release block's own 0x25c820 call through a second label 25 (0x262ba0 456 at 1596 B: the
// one site is still expanded), with the walk 25 (457), with 0x2641c0 expanded 25 (461), with both 25 (481), with the
// tail test on the held node 25 (417 at 1616 B), with a `short` prior state 25 (452). Ranking in 0x262ba0 with the
// release site a call: the prop index's first split piece 68 against the actor index's 43, so the index takes EBX, the
// last free register, and the actor index is re-read from its home; with the tail lookup a call as well two
// loop-carried values leave the loop-top and dispatch blocks and it is 40 against 47, the actor index keeps EBX from
// entry to exit and the link passes it in EAX. In the retail-shaped body (walk + expanded 0x2641c0) it is 126 against
// -15. Still BLOCKED-BY 0x262ba0 (0x25c820 expanded at its release site; about 30 points between the prop index and
// the actor index).
// B537: the swarm leader and squad actor lookups each tie 25. Runtime pool stride for the initial actor,
// reset target, or both 82/57/53; leader or squad dispatch with the runtime-stride reset 57/57.
// Initial runtime-stride actor with a named reset span 82; leader or squad dispatch with that span 27/27.
// All still push the handle for 0x262ba0.
// B541: The caller still pushes the actor for 0x262ba0, which retail passes in EAX. Swarm-specific cleanup 32,
// individual cleanup 46, sentinels through cleared span 68, clear around sentinel fields 71, three fill ranges
// 81, latch published actor 25, lookup from published actor 25, published actor for common phases 25, propagate
// reset sentinel 60, paired stdcall declarations 25.
// B545: Retaining the absolute slot for both actor lookups scored 85, retaining the byte displacement 25,
// and carrying the admitted actor pointer 87. Classifying the terminal update as individual, populated
// swarm or empty swarm scored 62/60 by dispatch order, selecting the individual actor pointer 57.
// Initializing the reset region by value scored 134, from static defaults 80, from a local record 152.
// Each form still pushes the actor for 0x262ba0.
// M3 lane 8 r262 (fast screen with 0x262ba0 (404), 0x263210 and 0x265680; control 25). Retail 0x262ba0 keeps the actor
// index in EBX for its whole body, spills `maximum` as a plain short (dword spill store, word reads) and keeps the three
// flags in stack bytes; ours gives EBX to the update flag inside the loop. In 0x262ba0: `maximum` a plain short 25
// (0x262ba0 432), with a short prior state as well 25 (432); the current-target test named once for its two uses 25
// (437); `view` declared in each block that uses it 25 (404); the sampling tests nested 25 (404). Still BLOCKED-BY
// 0x262ba0.
// The observation call still pushes the actor handle where retail passes it in EAX. Deferred
// terminal actor 25, deferred individual 25, deferred swarm 40, separate swarm and individual
// recipients 25, pool-relative reset record 62, reuse the record when the base is stable 80, pool-
// relative reset field 74, slot and incoming generation for common calls 154, slot and generation
// for the observation and reset 131.
// The observation call still pushes the actor handle where retail moves it to EAX. Saved swarm-
// flag address 25, saved handle field 25, both terminal addresses at admission 25, optional swarm
// handle field 50, individual first through that field 51, adjacent sentinel fill 47, two state
// blocks with their own sentinels 67, clear prefix then handle-bearing suffix 70, saved handle
// field with paired fill 47.
// Passing the admitted actor to the remaining updates before observation, after observation,
// or after the reset scored 25/25/25. Using the refreshed slot to admit reset and behavior scored 79.
// Clearing the paired target descriptors before the following state scored 108, with the actor
// carried across observation 108, with the refreshed reset receiver 124. Clearing the state first
// scored 101/101/118. The observation call still pushes the handle that retail passes in EAX.
// M3 lane 3 r340 (fast screen with 0x262ba0, control 404 there; 0x262ba0's file was another lane's this round, so nothing
// there): the listing again differs only at the 0x262ba0 call (`push ebx` for retail's `mov eax, ebx`). Forms here: the
// second lookup typed as the actor view 25 (same code); the two NONE stores after the clear in the other order 27; the
// inactive actor as an early exit clearing the global 75; the callee declared with a `long const` parameter 25; the
// clear sized as 0x24 longs 25. Still BLOCKED-BY 0x262ba0 (stacked actor).
// Grouping the first three calls, the observation and its successor, or observation through the
// refreshed actor lookup scored 25/25/25. Returning the refreshed actor from all eight calls scored
// 148. Returning the admitted actor address before or after observation scored 25/25. Passing
// the handle paired with that address through or from observation scored 85/73. A scoped actor
// publication holding the actor address, both address and handle, or the handle scored 25/25/25.
// Each still passed the actor to 0x262ba0 on the stack, where retail passes it in EAX.
// M3 lane 5 r279 (fast screen with 0x262ba0, 0x263210, 0x264330 and 0x265680; 25 here in every form; 0x262ba0 control
// 404 at 1624 B). Retail expands 0x25c820 at its four other callers (0x25d580, 0x25dac0, 0x25c570, 0x263210) and calls
// it only at 0x262ba0's release block (case 1's call merged into it). In 0x262ba0: the release pair inside case 3's
// deepest test with the other two tests jumping in 25 (404, same code), inside case 2's first test 25 (404, same code),
// so the release call's weight follows the merged block, not where the label sits; the actor re-read through actor_get
// at each loop use 25 (473 at 1648 B), at the post-loop uses 25 (501 at 1696 B); 0x2641c0's noinline declaration
// dropped (diagnostic, put back) 25 (509 at 1696 B, the release call still expanded: an expanded 0x2641c0 does not use
// up the caller's inline allowance). Still BLOCKED-BY 0x262ba0.
// Looking up terminal state in the admitted row array scored 85, with a separate fresh reset array 71.
// Reconstructing the admitted row from the reset row ordinal before or after the behavior callbacks
// scored 128/133. Recovering it from the fresh byte displacement of the row, first reset field or
// first sentinel scored 103/100, 107/127 or 108/129. The observation call still pushes the handle.
// M3 lane 1 r200 (fast screen with 0x262ba0 (control 404), 0x263210 and 0x265680; 25 here in every form). Reading of
// 0x262ba0: its actor index is never one whole allocation candidate (a stack parameter, each use its own piece) and the
// update flag takes EBX as the only free register; retail calls 0x265d30, 0x263210 and 0x265680 out of line as ours
// does. In 0x262ba0: the tracked index named once for the two closing guards 25 (404, same code); `update` declared
// ahead of `sample` 25 (402 at 1620 B); the prior state as `short` 25 (404), with `update` first 25 (406); `maximum`
// declared ahead of the actor pointer 25 (404). Still BLOCKED-BY 0x262ba0 (stacked actor).
// M3 lane 13 r191 (h2m fast with 0x262ba0 (control 404 at 1624 B, 35 calls against retail's 34), 0x263210, 0x264330,
// 0x265680, 0x25c820; 25 here in every form; all five in 0x262ba0, diagnostics): the release pair under an always-true
// `index != NONE` test 439 (1620 B, 0x25c820 still expanded); only the 0x25c820 call under that test 449 (1640 B, 34
// calls: 0x25c820 is then called as retail, so one enclosing test separates our link's expansion from retail's call, a
// calibration case); that with the walk through 0x26be00/0x26be30 432 (1628 B); with the walk and `update` at function
// scope cleared after its one use 451 (1632 B: the actor index then arrives from the stack into EDI); the guard and the
// function-scope `update` without the walk 464 (1640 B). The actor index stays a stack argument in each. Still
// BLOCKED-BY 0x262ba0.
// Building the handle from the live slot at entry, at admission, or for the observation pair
// scored 123/129/127 with the inline index lookup and 100/95/84 with the callable lookup.
// Generation-checked admission scored 142 inline or 72 through the pool routine. Occupied-slot
// admission scored 132, or 155 rebuilding the handle. The observer still takes a stack argument.
// M3 lane 11 r206 (fast screen with 0x262ba0, control 404 there; 25 here unless noted). Bisect of 0x262ba0's body,
// diagnostics each restored: the loop body cut to the traversal and the 0x263670 call gives a byte match here (the
// actor then arrives in EAX); the loop without its switch and its sampling block but with its closing three
// statements (the changed-state view, the 0x264330 call, the 0x25ac00 call) 25; that without all three closing
// statements a byte match here; without any one of them 25 each; the full loop without the switch 25, without the
// sampling block 25, without the closing statements 25, without the post-loop guards 25. So no one statement makes
// the actor a stack argument: it follows how much the loop body holds, as 0x2641c0's expansion (in another lane's
// file this round) would change. Forms in 0x262ba0: the motion and sample records declared at function scope 25
// (404, same code); case 2's position at function scope 25 (404); `sampled_one` as `long` 25 (408); `next` declared
// bare after the actor pointer 25 (404); its three inline-depth pragmas dropped (diagnostic) 25 (613, 1784 B).
// Still BLOCKED-BY 0x262ba0.
// M3 lane 15 r190 (fast screen with 0x262ba0, 0x264210, 0x2641c0, 0x263210, 0x264330, 0x265680, 0x25c820 and 0x25d700;
// 25 here in every form; 0x262ba0 control 404 at 1624 B). New reading of the blocker: the four places where our link
// expands a callee that retail calls (0x25d700 three times, held off on main by the three inline-depth pragmas, and
// 0x25c820 at the release block) and the one where it would without 0x2641c0's noinline declaration (0x264210's call)
// are all one step of call-site frequency apart. Diagnostic, restored (a file-local inline predicate returning false,
// tested for an early return ahead of the loop, which folds away but halves every later site's frequency): with it
// and no pragmas 0x262ba0 is 464 at 1584 B, byte for byte the code it gives with the pragmas kept (all three 0x25d700
// sites and the release 0x25c820 are then calls, as retail's); the pragmas dropped without it 613 (1784 B); with it,
// no pragmas and 0x2641c0's noinline declaration dropped 443 at 1640 B (the sampler expanded in the loop as retail's)
// with 0x264210 114, and with the same folded exit in 0x264210 that function matches again with its call. So one
// frequency step of the link's inline limit gives retail's choice at all five sites: a calibration of the build,
// not a source form. On that base (all five sites as retail's): the walk through 0x26be00/0x26be30 467 (1648 B,
// frame 0xa0), with a `short` prior state 471, with a plain word maximum as well 471; main's loop with a plain word
// maximum 448. The actor index is still pushed in each: in the loop's colouring pass the walk's index value (17
// references over the whole loop, priority 54) takes EBX, the last free register, ahead of the actor index, whose
// loop piece is then left in its stack home. Body unchanged; BLOCKED-BY 0x262ba0 (the link's inline limit one
// frequency step above retail's, and the index value outranking the actor index).
// M3 lane 5 r289 (fast screen with 0x262ba0, 0x263210, 0x264330, 0x265680, 0x264210 and 0x2641c0; 25 here in every
// run). All in 0x262ba0, whose stack argument is the one row left here: its three flags as one three-element bool
// array 25 (0x262ba0 404 -> 394 at retail's size and frame, a lead recorded there, but the actor index is still
// read from its stack home); the sample and update flags as a two-element array 25 (405); update copied from
// sample after the threshold test 25 (438); the prop index at function scope 25 (404); a const copy of the actor
// index for the loop's calls 25 (404). Still BLOCKED-BY 0x262ba0.
// M3 lane 6 r288 (h2m fast with 0x262ba0, 0x263210, 0x264330, 0x265680, 0x264210 and 0x2641c0, all but 0x262ba0 MATCH;
// 25 here in every form; 0x262ba0 control 404 at 1624 B). All in 0x262ba0: `next` declared in a top-tested `for`'s
// init 404; the first prop index read through the existing typed actor prop view 404; the prop index `long const`
// 404; `maximum` declared after `sampled_one` 404; the sampling arm's chained flag store written `update = sample =
// true` 404 (all five the same code). 0x2641c0 sits at frequency one in 0x264210 (called there in retail) and in the
// loop under one test here (expanded in retail), so its split decision is the link's inline threshold, as the earlier
// readings say. Still BLOCKED-BY 0x262ba0 (stacked actor index).
// M3 lane 15 r192 (fast screen with 0x262ba0, 0x264210, 0x2641c0, 0x263210, 0x264330 and 0x265680, all but 0x262ba0
// MATCH; 25 here in every form; 0x262ba0 control 404). Allocator ledger of 0x262ba0 on main: the actor index's loop
// piece is not refused a register by the update flag; it is left uncoloured because its weighted cost is -40 (its
// in-loop uses are pushes of a stack argument, which cost nothing from memory: +68 from four blocks, the other
// thirteen +0, against -24 over six unreferenced blocks), so it only gets a register where it arrives in one. Forms in
// 0x262ba0 (each 25 here): `update` set directly from the sampling test 439 (1616 B); the sampler's failure as
// `if (!sample-call) sample = false; else if (...)` 460 (1652 B), the same nested 460; the walk as `for (index = first;
// index != NONE; index = next)` 473 (1580 B); `update` as long 408; the flags declared after the 0x263670 call 404 (same
// code). Body unchanged; BLOCKED-BY 0x262ba0.
// M3 lane 2 r195 (h2m fast with 0x262ba0, 0x263210 and 0x265680; 25 here in every form; 0x262ba0 control 404 at 1624 B;
// 0x2641c0's noinline declaration is in another lane's file again). In 0x262ba0: the unsampled arm's two counter adds
// as one sum with the tracked-prop bonus as a conditional term 417 (1620 B); `update` assigned false in the unsampled
// arm instead of at its declaration (`sample` kept there) 439 (1616 B); case 2's third-flag arm as an early `break`
// instead of the else chain 404 (same code); case 1 as early `break`s (`if (p[0x27] || !0x25d610) break;`, the
// 0x25c820 call in its own failing arm) 407; that with the one-sum adds 426 (1616 B). The actor index stays a stack
// argument in each. Still BLOCKED-BY 0x262ba0.
// M3 lane 11 r211 (H2M_FAST with 0x262ba0, 0x263210, 0x264330, 0x265680, 0x264210 and 0x2641c0, all but 0x262ba0 MATCH;
// 25 here in every form; 0x262ba0 control 404). Allocator reading of 0x262ba0 on main: the actor index is cut into four
// pieces (the head piece EAX, a sampling piece ESI, the loop piece left uncoloured, a tail piece EBX) while the prop
// index holds EDI over the whole loop. Forms there, each adding register references of the actor index: the actor
// pointer fetched again after the two entry calls for the list head 424 (1620 B); case 3's decrement test through a
// fresh actor lookup 426 (1628 B); the unsampled arm's bonus test so 440 (1632 B); the target test so 420 (1632 B); the
// tail's actor pointer fetched again after the loop 434 (1632 B). Body unchanged; BLOCKED-BY 0x262ba0.
// M3 lane 13 r202 (H2M_FAST with 0x262ba0, 0x263210, 0x264330 and 0x265680, all but 0x262ba0 MATCH; 25 here in every
// form; 0x262ba0 control 404 at 1624 B). In 0x262ba0: the prior state as a `word` read and compared at word width 404
// (retail compares a stack word); the update flag copied into a block-local `admit` at the sampling block's top for its
// one test 404; the next link read after the flag declarations 404; the word prior state with the block-local copy 404;
// the word prior state with the late next link 404 (the same code each but for slot order: the actor index stays a
// stack argument). Still BLOCKED-BY 0x262ba0.
// M3 lane 3 r360 (H2M_FAST with 0x262ba0, control 404 there; 0x262ba0's file is on this round's avoid list, so only
// caller forms). Diagnostic: a file-local inline predicate returning false, tested for an early return just ahead of
// the 0x262ba0 call (folds away, halves that site's frequency) 25, 0x262ba0 404 (same code: the caller's call-site
// frequency does not reach the callee's inline choices, unlike the folded test inside 0x262ba0 that lane 15 r190
// measured); the call's argument read from the global just stored 25; the parameter `long const` 25; the closing NONE
// store written in both arms of the `actor[6]` test 26; the actor pointer to const bytes 25. Body unchanged; still
// BLOCKED-BY 0x262ba0.
// M3 lane 3 r361 (reduced-image screen with 0x262ba0, 0x263210, 0x265680, 0x264330, 0x264210 and 0x2641c0; 25 here in
// every form; 0x262ba0 control 404 at 1624 B). Forms in 0x262ba0 and its sampler: 0x2641c0's noinline declaration and
// the three inline-depth pragmas all dropped 696 there at 1844 B (every site expands, so no per-caller budget stops
// the later ones; 0x264210 114); the noinline declaration dropped with a folded early return ahead of 0x264210's call
// (diagnostic, round 190's finding re-measured) 509 there at 1696 B with 0x264210 MATCH; the completion view with the
// tracking base test written out as the view accessor has it 427 (1628 B); the cases in retail's layout order
// 0/4/2/1/3 with the release pair written in each arm in place of the gotos 503 (1692 B, aligned 200), and that with
// the declaration and pragmas dropped 757 (1900 B). The actor index stays a stack argument in each. Body unchanged;
// still BLOCKED-BY 0x262ba0 (one step of call-site frequency at five sites, a build calibration).
// M3 lane 15 r203 (reduced-image screen with 0x262ba0, control 404 there at 1624 B; 25 here in every form; 0x262ba0's
// and 0x2641c0's files are both on this round's avoid list, so only caller forms): `if (!actor[6]) { g_46fc80 = NONE;
// return; }` with the rest unnested 75; the swarm-mode byte read through the typed actor view 25 (same code); the
// swarm arm ending in its own NONE store and return 32; the reset lookup and its three stores in a block of their own 25
// (same code); 0x204ca0's argument read from the global just stored 85 (first +0x0). Body unchanged; still BLOCKED-BY
// 0x262ba0.
// M3 lane 1 r221 (fast screen with 0x262ba0, control 404 there; 25 here in every form): the one difference is the
// actor index pushed where retail passes it in EAX, and that is decided in 0x262ba0, whose note has this round's
// forms. On lane 13's retail-shaped body of 0x262ba0 (462 there): the walk cursor's address captured 25 (494 there);
// the flags written through an address-taking inline setter 25 (442 there); the two flag assignments in retail's
// order 25 (442); the sampler's result tested the other way round 25 (459); the context record declared first 25 (442);
// a noinline redeclaration of 0x26be00 and an out-of-line 0x26be30 call after the loop 25 each (462, same code). A
// forced-ranking search there: the whole actor index needs a first-pass count of 65 (it has 17, the walk index's loop
// piece 64); with that one decision 0x262ba0 takes the index in EAX (350 there), and on main's body of 0x262ba0 the
// same decision changes nothing. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 16 r248 (reduced-image screen with 0x262ba0, 0x263210, 0x264330, 0x265680 and 0x264b50; 25 here in every form;
// 0x262ba0 control 404 at 1624 B). In 0x262ba0: `update` declared at function scope and cleared per node 404 (same
// code); the two flags set in separate statements 404; the prior state held as a `short` 404; `sample` and `update` at
// function scope beside the sampled flag, cleared per node 402 (1620 B, a declaration order, not kept). Here: the reset
// block through the typed actor view 25 (same code). Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 8 r292 (reduced-image screen with 0x262ba0, 0x263210, 0x264330, 0x265680, 0x2641c0, 0x264210, 0x264b50 and
// 0x25c820, all but 0x262ba0 MATCH each run; 25 here in every form; 0x262ba0 control 404 at 1624 B). Retail's 0x262ba0
// calls 0x25c820 once and expands 0x2641c0. In 0x262ba0: the release label's 0x25c820 call held out of line by the
// inline-depth pragma 450 (1580 B; two calls remain, they do not merge); that with case 1's call going to it (one
// call, as retail) 490 (1540 B); 0x2641c0's noinline declaration dropped with 0x264210's call held out of line by the
// inline-depth pragma (0x264210 and 0x2641c0 stay MATCH) 509 (1696 B); that with the release pragma 446 (1636 B); that
// with the single call 434 (1600 B: retail's inline set, the actor index still not coloured in the first pass, so it
// stays a stack argument). All restored. Still BLOCKED-BY 0x262ba0.
// M3 lane 7 r286 (reduced-image screen with 0x262ba0, control 404 there at 1624 B; 25 here; 0x262ba0's file is on
// this round's avoid list, so only caller forms). The one difference is still the actor index pushed for 0x262ba0
// where retail passes it in EAX; the other rows are the one-byte shift behind it. Forms: the swarm test negated with
// the six-call arm first 40; the global store written ahead of the actor lookup 25; the swarm byte as a two-case
// `switch` 25; the index for the 0x262ba0 call through a named copy 25; the active byte tested through a named bool
// 25 (the four the same code). Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 2 r210 (reduced-image screen with 0x262ba0, 404 there at 1624 B; control 25): the reset lookup's local declared
// at the top and assigned in place 25; the reset block's three stores each through a fresh `actor_get` 69 (276 B); the
// swarm tests written `!= 0` with the call on its own line 25; the 0x454 store as `*(word *) = 0xffff` 26 (270 B); the
// active test `!= false` 25. 0x262ba0's convention comes from the expanded 0x2641c0, whose noinline declaration is in
// a file another lane held this round. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 8 r295 (reduced-image screen with 0x262ba0, control 404 there at 1624 B; 0x262ba0's file is on this round's
// avoid list, so only caller forms). The one difference is still the actor index pushed for 0x262ba0 where retail
// passes it in EAX (the rest of the body, the reset block and the swarm arm included, is retail's). Forms: the global
// store moved inside the `actor[6]` arm 28 (+0x23); the same with a NONE store ahead of the lookup 28; the actor
// pointer as `byte const *const` 25 (same code); as `byte *const` 25; the reset block's clear through
// `&current[0x41c]` 25 (same code each). Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 12 r245 (reduced-image screen with 0x262ba0, 0x263210, 0x264330, 0x265680, 0x264b50, 0x264210 and 0x2641c0,
// all but 0x262ba0 MATCH each run; 25 here in every form; 0x262ba0 control 404 at 1624 B). Allocator reading of
// 0x262ba0 on main: the actor index is cut into a head piece (EAX), a piece over the entry calls (ESI), the loop piece
// (not coloured, weighted cost at or below zero) and a tail piece (EBX); in the loop EBX goes to the update flag and
// EDI to the walk index. Forms there, each adding or moving references of the actor index: every loop read of the
// actor's fields through a fresh lookup by the index 473 (1648 B); the target test named once per node and used at its
// three sites 434 (1616 B, first +0x6); the entry flag read through a fresh lookup 433; the node passed to 0x263670
// through the byte pointer 404 (same code); `update` and `sample` declared in separate statements 402 (1620 B, a
// declaration order, not kept). The actor index stays a stack argument in each. Body unchanged; still BLOCKED-BY
// 0x262ba0.
// M3 lane 2 r212 (reduced-image screen with 0x262ba0, 404 there at 1624 B in every run; control 25; 0x262ba0's file is
// on this round's avoid list, so only caller forms): the reset block's 0x454 store ahead of its 0x450 store 27; the
// swarm arm as `if (actor[7] && field) swarm_update(); else if (!actor[7])` 45 (272 B); 0x262ba0's argument read back
// from the global just stored 25 (same code, where the same read for 0x204ca0 gave 85); the reset block through the
// first actor pointer with no second lookup 98 (254 B: retail looks the actor up again); the argument through an
// unsigned round trip 25 (same code); the swarm arm ending in its own NONE store and return, test written `!= 0`, 32.
// The index is still pushed for 0x262ba0 where retail passes it in EAX. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 14 r214 (reduced-image screens with 0x262ba0, 404 there as control, and its six matched neighbours; 0x262ba0's
// file is open this round): five forms of 0x262ba0's `update` flag, which keeps EBX from the actor index there (see its
// note): 25 here in every form. Retail expands 0x2641c0 in 0x262ba0 and calls it in 0x264210, where this build's link
// expands both or neither, and our link expands 0x25c820 at 0x262ba0's release site where retail calls it, so the
// rank the actor index needs comes only with both. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 3 r371 (reduced-image screen with 0x262ba0, control 404, and its six matched neighbours, MATCH each run):
// five forms of 0x262ba0's sampling flags (listed in its note) 25 here in every form. The allocator trace of 0x262ba0
// gives EBX to the update flag in the loop and EDI to the walk index, which retail reloads from its stack slot at most
// uses, so the whole actor index never holds one register there. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 2 r214 (reduced-image screens with 0x262ba0, 0x263210, 0x264210, 0x2641c0 and 0x25c820; 25 here in every
// form): in 0x262ba0, the walk through 0x26be00/0x26be30 reading the iterator's index at each use 443 (1616 B); that
// with 0x2641c0's noinline declaration dropped 497 (1680 B; 0x264210 then expands it, 114); the walk with `update`
// declared ahead of `sample` 442; with `sampled_one` declared after the walk starts 443; with the two closing target
// tests on one lookup 463 (1596 B: retail looks the target up twice). On the walk the allocator ranks the loop's index
// value (17 references over the whole loop) first for EBX, while the actor index's weight falls below zero over the
// loop blocks that do not use it, so it stays a stack argument. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 2 r215 (reduced-image screen; control 25; 0x262ba0's file is on this round's avoid list, so only caller
// forms). Listing of 0x262ba0 against retail re-read: retail takes the index in EAX and keeps it in EBX for the whole
// body because its two per-node sampling flags are stack bytes set with immediates and its saved state is a stack word,
// where ours gives EBX to the update flag. Forms here: a named copy of the index used by every call 25; the two flag
// tests written `!= false` 25; the second actor pointer declared at the top beside the first 25; the index's global
// store ahead of the first lookup 25 (the four the same code); the non-swarm arm written first under `if (!actor[7])`
// 40. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 12 r250 (reduced-image screen with 0x262ba0, control 404, and 0x2641c0, 0x264210 and 0x25c820, MATCH each
// run): five forms of 0x262ba0's body (listed in its note) 25 here in every form; the index is still pushed for
// 0x262ba0 where retail passes it in EAX. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 8 r302 (reduced-image screen with 0x262ba0, control 404 at 1624 B, and 0x263210, 0x264330, 0x265680 and
// 0x264b50, MATCH each run). Call census of 0x262ba0: retail 34 calls, ours 35; ours calls 0x2641c0 and 0x25c780 (the
// release site's expanded 0x25c820) where retail calls 0x28fa60 (from the expanded 0x2641c0) and has no 0x25c780.
// Forms in 0x262ba0: the node read as `byte *p` first with the typed node a cast of it 404; the prior state read ahead
// of the next link 404; `sampled_one` typed `char` 404; the walk index `long const` 404; `sampled_one` declared ahead
// of the actor lookup 404 (all five the same code); the listed `if (!0x2641c0(...)) sample = false;` re-measured 460
// (1652 B). 25 here in every form; the index is still pushed. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 16 r258 (reduced-image screen with 0x262ba0, control 404 at 1624 B, and 0x2641c0 and 0x264210, MATCH each
// run): the one difference is still 0x262ba0's argument, pushed where retail passes it in EAX. Forms in 0x262ba0's
// body: `sample` and `update` in separate declarations with `sample` first 404 (same code); `update` declared first
// in the loop, ahead of the walk index, 402 (1620 B); the sampling arm as `sampled_one = update = sample = true;`
// after the counter reset 405; the counter test written `*(short *)(actor + 0x50) <= *(short *)(p + 0xc)` 404 (same
// code); the sampling block's test written `sample == true` 414 (1620 B). 25 here in every form. Body unchanged;
// still BLOCKED-BY 0x262ba0.
// M3 lane 13 r222 (reduced-image screen with 0x262ba0, control 404 at 1624 B, and 0x263210, 0x264330, 0x265680,
// 0x264b50, 0x264210, 0x2641c0 and 0x25c820, MATCH each run unless said; 25 here in every form). Forms in 0x262ba0:
// the release pair through a plain file-local helper (no `__forceinline`) 404 (same code: 0x25c820 is still expanded
// inside it); the same helper declared `inline` 404; that helper with 0x2641c0's noinline declaration dropped 509
// (1696 B; 0x264210 then expands 0x2641c0, 114); retail's expanded walk (index and next in iterator cells, the index
// copied once per node) 443 (1616 B). Lead, no gain: retail's release site sets the prop index up in EAX before it
// pushes the actor, so 0x25c820's parameters read (actor, prop); declared that way with every call swapped, 0x25c820
// and its four other callers still match and 0x262ba0 is the same code (404). Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 13 r224 (reduced-image screen with 0x262ba0 (404 at 1624 B), 0x264210, 0x2641c0, 0x263210 and 0x264330; 25
// here in every form). Allocator reading in 0x262ba0: the actor index's whole-function candidate (17) colours after the
// `update` byte (30, EBX), and with the flags in memory (diagnostic) it is still not coloured ("weighted cost <= 0":
// its loop uses are mostly pushes, free from memory), so the prop index takes EBX; retail's index lives in EBX and is
// passed there to 0x1e2150, 0x2683f0 and 0x25ac00 as ours reloads it for. Retail also tail-merges case 1's 0x25c820 call
// into the release block's call. Forms in src/unknown_265cb0.cpp: 0x2641c0's noinline declaration dropped with its body
// as one result local (single exit) 0x262ba0 489 at 1684 B, 0x2641c0 15; dropped with 0x264210's call result in a named
// bool 509 at 1696 B; dropped with 0x2641c0 reading its point parameter directly (no pointer to it) 509, 0x2641c0 still
// MATCH; 0x264210's prop reference through the existing prop_ref_get, noinline kept, 404 (0x264210 MATCH, same code);
// that with the noinline dropped 509 (0x264210 114 at 139 B in each dropped form: it still expands 0x2641c0). Body
// unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 15 r219 (fast screen with 0x262ba0, control 404 at 1624 B, and 0x2641c0, 0x264210, 0x263210 and 0x264330,
// MATCH each run): six forms of 0x262ba0's flags on its recorded three-element array lead (listed in its note),
// 0x262ba0 395 to 453; 25 here in every form, the index still pushed for 0x262ba0. Body unchanged; still BLOCKED-BY
// 0x262ba0.
// M3 lane 13 r227 (reduced-image screen with 0x262ba0, control 404 at 1624 B, and 0x263210, 0x265680, 0x2641c0, 0x264210
// and 0x25c820, MATCH each run). Allocator reading of 0x262ba0 on main, first pass: the actor index 17 (332 over 18
// referenced blocks, less 315 over 62 blocks it only lives through) under `update` 30 (its `= false` in the loop's top
// block, 11 candidates, gives 44) and the walk index 118. Forms in 0x262ba0: the parameter `long const` 404 (same code);
// the first tracked-prop test through a fresh actor lookup 420 (1632 B); `update` declared after the 0x263670 call 405;
// diagnostics, never kept: an extra guarded release call ahead of the walk with the loop disabled 456 (1600 B), and the
// body cut to its two entry calls plus a release-and-notify pair 1985 (73 B), where 0x262ba0 takes the index in EAX
// (`mov ebx, eax`) and this function MATCHES: the block is only 0x262ba0's colouring of its parameter. 25 here in the
// other forms. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 11 r236 (reduced-image screen with 0x262ba0, control 404 at 1624 B, and 0x263210, 0x264330, 0x265680,
// 0x264210 and 0x2641c0, MATCH each run; control 25): the global index store ahead of the actor lookup 25; the actor
// pointer `byte const *` 25; the swarm flag read into a named bool 25; the short field's NONE store cast `(short)` 25;
// the parameter `long const` 25 (all the same code; 0x262ba0 404 in each, still taking the index on the stack). The
// callee has this function as its only caller, so the push is its own colouring of the parameter. Body unchanged;
// still BLOCKED-BY 0x262ba0.
// M3 lane 16 r266 (reduced-image screen with 0x262ba0, control 404 at 1624 B in every run; control 25). 0x262ba0 is now
// a contributor's finished function, so only caller forms: the active test written `!= 0` 25; the closing NONE store
// written in each arm of the active test (an else arm added) 26; the actor pointer as `char *` 25; the swarm field test
// written `!= 0` 25; the second lookup and the reset in their own braces 25 (the 25s the same code). The index is
// still pushed for 0x262ba0. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 1 r241 (fast screen; control 25, the one difference the index pushed for 0x262ba0 where retail passes it in
// EAX). Caller forms: the reset's lookup assigned back to `actor` (no second pointer) 84 (first +0x1); the swarm tests
// read through the reset's pointer 84; the global's actor store moved inside the active test 28 (+0x23); the reset's
// two NONE stores as one chained store, the long first 25 (same code); the reset through a fresh lookup at each of its
// three stores 69 (276 B). Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 8 r311 (full check: 25 at 269/269 B, first +0x2b): the listing differs only at the 0x262ba0 call (`push ebx`
// for retail's `mov eax, ebx`); every other differing row is a call displacement one byte behind it. That register
// is 0x262ba0's own colouring of its parameter (404 there, this function its only caller), and 0x262ba0 is a
// contributor's finished function, so no body form there is ours to try; the caller forms are listed above. No new
// form this round. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 8 r317 (fast screens with 0x262ba0, whose body is now this machine's, and 0x263210, 0x264330 and 0x265680,
// MATCH each run; 25 here in every run): eight forms of 0x262ba0's walk aimed at the register argument (listed in its
// note) leave the index pushed. With the node fetched from `next` first (the three flags then in stack bytes, as
// retail) the walk index (40) still takes EBX ahead of the whole actor index (17); with the sampling test also reading
// a second actor lookup (a diagnostic only) the frame is retail's 0xa0 and the actor row offset gets retail's saved
// slot, but the walk index (72) still outranks the actor index (37). Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 13 r233 (fast screens with 0x262ba0, 0x263210, 0x264330, 0x265680, 0x2641c0, 0x264210 and 0x25c820, MATCH
// each run; 25 here in every run). Allocator reading of 0x262ba0: the node 634 (EBP), the case-3 view 156 (EDI), the
// walk index 118, `update` 30 (EBX, its loop-top clear worth 44), the whole actor index 17, never coloured. Forms in
// 0x262ba0 (listed in its note): `update` at loop scope cleared after its test 428 (1616 B), its clear at the loop
// end 428, declared beside `sampled_one` 430, with a `short` prior state 429; a diagnostic with 0x25c820 called at both
// sites as well 451 (1580 B). With `update` off EBX the walk index takes it; the actor index stays a stack argument.
// Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 6 r321 (h2m fast with 0x262ba0 (404 at 1624 B each run), 0x1e36d0 and 0x1e3860, both MATCH; 0x262ba0's file
// is on this round's avoid list, so caller forms only): the reset's fresh lookup stored back into `actor` 84 (first
// +0x1); the memset's start written `&current[0x41c]` 25; the swarm test as `if (!actor[7]) {...} else if (field)` 40;
// the reset's lookup made ahead of the 0x1e36d0 call 44 (first +0xc); the swarm field read into a named `long` 25.
// Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 2 r231 (reduced-image screens; control 25). LEAD in 0x262ba0, held as a patch, not kept there (that body's
// count rises from 404 to 548 and it calls a helper retail does not have): with 0x262ba0's release pair in a
// file-local inline helper called from each releasing arm, 0x262ba0 keeps the actor index in EBX from entry to exit
// and takes it in EAX, and this function MATCHES (reduced-image screen and fast check; six more forms on that base
// match it too). Ten other forms of that body leave the argument on the stack and this function at 25 (all listed in
// 0x262ba0's note). Still BLOCKED-BY 0x262ba0. Body unchanged.
// AC753: still push EBX for 0x262ba0 where retail copies it to EAX. The
// other 85 instructions agree after resolving targets. The periodic view's
// admission and swarm fields, direction sentinels in the reset view, or one
// control view for both lookups scored 25 each. Splitting the clear at the
// jump, focus or prop selection fields scored 74/102/72. The current slot via
// data_datum_iterator_set_current at entry, reset or both scored 82/57/89.
// AC768. The call to 0x262ba0 still pushes EBX instead of copying it to EAX.
// Second lookup with a generation check inline or by call 141/76, occupied slot 96/84.
// Guarded preparation returning a bool or the admitted row before or after observation 25 each.
// A row output with a bool 76, through all common updates 253 (left a call and lost 0x1e2f50).
// The handler view on the initial actor 25, actor_perception_index at dispatch 62 (can change rows).
// The actor still goes on the stack at +0x3e. Read the published handle at each use 183,
// or once for all remaining calls before 0x262ba0, after it or after 0x204ca0 25/95/101.
// Read it in a helper for the observation pair or the common update 25/227
// (the latter loses 0x1e2f50). Return the swarm test from the common update starting
// at preparation, observation or the following call 185 each (both behavior calls expand).
// Internal linkage, callee cleanup or caller cleanup on 0x1e34e0 itself 25/25/25.
// 0x262ba0 stays at 404 with a stack argument and ret 4 throughout.
// M3 lane 13 r237 (fast screen with 0x262ba0, control 404, and 0x263210 and 0x265680, MATCH each run): five forms of
// 0x262ba0's loop flags, prior state and case 2 (listed in its note, 0x262ba0 402 to 433) 25 here in every form; the
// index is still pushed for 0x262ba0. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 5 r330 (fast screen with 0x1e36d0 and 0x1e3860, both MATCH each run; control 25): the published-actor store
// ahead of the lookup 25; the reset's fresh lookup and its stores in their own `{}` block 25; the swarm tests written
// `!= 0` 25; the parameter `long const` 25; the actor pointer `byte *const` 25 (all the same code: the only real
// difference is still the pushed argument to 0x262ba0, retail's `mov eax, ebx`). Retail's 0x262ba0 expands 0x2641c0
// (no call to it; its 0x28fa60 call and a reuse of the cached masked actor offset sit in 0x262ba0), which this build
// keeps out of line through its existing noinline declaration. Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 1 r254 (fast screens with 0x262ba0, 404 at 1624 B unless noted, and the changed callee, MATCH each run;
// control 25): the keyword `inline` on one callee of 0x262ba0 at a time (it stays out of line, so 0x262ba0 loses that
// callee's register summary): on 0xb9dd0 25; on 0x1e2150 25; on 0x1e5240 25 (0x262ba0 440); on 0x25ac00 25; on
// 0x25c230 25; on 0x25c820 25; on each of 0x25c860, 0x25d610, 0x25d690, 0x25d700, 0x25d740, 0x25da40, 0x263210,
// 0x263670, 0x2640c0, 0x264330, 0x264b50, 0x265680, 0x265d30, 0x2683f0, 0x28fa60 and 0x2641c0 25 (0x262ba0 404 in
// all sixteen). The index is still pushed for 0x262ba0. Body unchanged; still BLOCKED-BY 0x262ba0.
// andrewnakas lanes HP, HR and HS (reduced image, control 25). The whole 25 is the actor index pushed to 0x262ba0
// where retail passes it in EAX (retail 0x262ba0 reads EAX on entry and ends `ret 0`, ours `ret 4`; a convention
// scan of every callee of every open function finds only this one and 0x38450's). It follows 0x262ba0's own
// allocation (404): its LTCG inline traces show 0x25c820 expanded at the release label (cost 53, frequency 0.797,
// final 54) where retail calls it (tail-merged with case 1's call); keeping it a call needs frequency 0.296 or less,
// which neither a guarded loop nor more switch cases reach. `#pragma auto_inline(off)` on 0x25c820 leaves this at 25
// (0x262ba0 450) and costs 0x25c570 128, 0x25d580 86, 0x25dac0 103 and 0x263210 53: retail expands 0x25c820 in those
// four and calls it only at 0x26309f. Body unchanged.
// M3 lane 16 r281: BLOCKED-BY 0x262ba0 (its actor index stays a stack argument). Measured from 0x262ba0's side (fast,
// with 0x264330, 0x265680, 0x263210 and 0x264210 MATCH each run): `#pragma inline_depth(0)` around both 0x25c820 calls
// 25 (0x262ba0 450, 1580 B); around case 1's call only 25 (0x262ba0 404, same code); both plus the walk through the
// existing 0x26be00/0x26be30 25 (0x262ba0 497, 1556 B); both plus the sample and update flags at function scope 25
// (0x262ba0 450); all three together 25 (0x262ba0 497). Body unchanged.
// M3 lane 5 r339 (fast screen with 0x1e36d0 and 0x1e3860, both MATCH each run; control 25): the active test written
// `!= 0` 25; the second lookup's pointer `byte *const` 25; the two sentinel stores in the other order 27; the swarm
// field read as `((long *)actor)[7]` 25; the swarm test held in a named bool 25. The index is still pushed for 0x262ba0
// (its file is another lane's this round). Body unchanged; still BLOCKED-BY 0x262ba0.
// M3 lane 15 r242 (reduced-image screen with 0x1e36d0 and 0x1e3860, MATCH each run, and 0x262ba0, 404 each run; control
// 25): an inactive actor handled by an early return that also clears the published actor 75 (first +0x29); the reset
// through the typed actor view (the field addresses for the memset and the dword sentinel) 25 (same code); the reset in a
// file-local inline taking the index 25 (same code); in 0x262ba0, the walk's head read through a named second lookup 25
// and `sampled_one` declared ahead of `maximum` 25 (0x262ba0 404 both, same code). Body unchanged; still BLOCKED-BY
// 0x262ba0.
// M3 lane 1 r261 (fast screen with 0x262ba0, control 404 at 1624 B, and 0x263210, 0x265680, 0x264330, 0x264210, 0x2641c0
// and 0x264b50, MATCH each run; control 25), five forms of 0x262ba0's loop flags and actor lookup, 25 here in every one
// (the index is still pushed for 0x262ba0): the three flags as the elements of one local `bool` array 25 (0x262ba0 394
// at retail's 1616 B, the grouped-flags lead's code); the three as bits of one function-scope `long` 25 (0x262ba0
// 450); the sample and update flags as bits of a per-node `long` 25 (0x262ba0 451); the actor row offset in a named
// local used by both lookups 25 (0x262ba0 404, same code); the flag array with a plain word maximum 25 (0x262ba0 427).
// Body unchanged.
// andrewnakas lane JB (2026-12-18, full build with stand-in SDK headers): MATCH, body unchanged. 0x262ba0 now takes the actor
// index in EAX (see the note above it in src/unknown_264330.cpp), so this call passes it with `mov eax, ebx`, as retail does.
// @retail 0x1e34e0
void function_1e34e0(long actor_index)
{
	byte *actor = (byte *)actor_get(actor_index);
	g_46fc80 = actor_index;
	if (actor[6])
	{
		function_1a6f70(actor_index);
		function_1e3790(actor_index);
		function_262ba0(actor_index);
		function_204ca0(actor_index);
		function_26dde0(actor_index);
		function_266640(actor_index);
		function_267c50(actor_index);
		function_1e36d0(actor_index);
		byte *current = (byte *)actor_get(actor_index);
		memset(current + 0x41c, 0, 0x90);
		*(long *)(current + 0x450) = NONE;
		*(short *)(current + 0x454) = NONE;
		function_258660(actor_index);
		function_1a7cc0(actor_index);
		actor_behavior_current_update44(actor_index);
		function_1e3860(actor_index);
		actor_behavior_current_update48(actor_index);
		if (actor[7])
		{
			if (*(long *)(actor + 0x1c)) swarm_update(actor_index);
		}
		else
		{
			function_25a380(actor_index);
			function_1f3190(actor_index);
			function_1f38c0(actor_index);
			function_298370(actor_index);
			function_1fc7e0(actor_index);
			function_1e4390(actor_index);
		}
	}
	g_46fc80 = NONE;
}

// @retail 0x1e2f50
void function_1e2f50()
{
	byte *globals = (byte *)g_4f55d0;
	*(short *)(globals + 6) = *(short *)(globals + 8);
	globals[3] = false;
	globals[4] = false;
	globals[0xa] = false;
	globals[0x10] = false;
	*(short *)(globals + 8) = 0;
	*(short *)(globals + 0xc) = *(short *)(globals + 0xe);
	*(short *)(globals + 0xe) = 0;
	long last = 0;
	short remaining = 5;
	s_actor_iterator iterator;
	if (globals[1])
	{
		iterator.iterator.data = g_4f55f0;
		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.active_only = true;
	}
	byte *actor;
	while ((actor = (byte *)function_1e46c0(&iterator)) != NULL) actor[0x48] = false;
	if (globals[1])
	{
		iterator.iterator.data = g_4f55f0;
		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.active_only = true;
	}
	while ((actor = (byte *)function_1e46c0(&iterator)) != NULL)
	{
		if (remaining <= 0) break;
		if ((short)iterator.actor_index > *(short *)(globals + 0x368)) { actor[0x48] = true; --remaining; }
		last = iterator.actor_index;
	}
	if (remaining > 0)
	{
		if (globals[1])
		{
			iterator.iterator.data = g_4f55f0;
			iterator.iterator.index = NONE;
			iterator.iterator.datum_index = NONE;
			iterator.active_only = true;
		}
		while ((actor = (byte *)function_1e46c0(&iterator)) != NULL)
		{
			if (remaining <= 0) break;
			if ((short)iterator.actor_index > *(short *)(globals + 0x368)) break;
			last = iterator.actor_index;
			actor[0x48] = true;
			--remaining;
		}
		if (remaining > 0) last = NONE;
	}
	*(short *)(globals + 0x368) = (short)last;
	function_2959c0();
	function_x66da2b(&iterator, true);
	while ((actor = (byte *)function_1e46c0(&iterator)) != NULL)
	{
		if (actor[0xd])
		{
			long index = iterator.actor_index;
			byte *current = (byte *)actor_get(index);
			long unit = *(long *)(current + 0x18), proxy = *(long *)(current + 0x1c);
			function_1e2a90(index);
			if (unit != NONE) function_b8540(unit);
			else if (proxy != NONE) swarm_delete(proxy);
		}
		else if (*(short *)(actor + 0x84) > 0)
		{
			long index = iterator.actor_index;
			g_46fc80 = index;
			if (function_1e35f0(index)) function_1e3b60(index);
		}
	}
	function_x66da2b(&iterator, true);
	while ((actor = (byte *)function_1e46c0(&iterator)) != NULL)
		if (*(short *)(actor + 0x84) > 0) function_1e34e0(iterator.actor_index);
}

struct s_actor_position_state
{
	s_actor_position_state();
	volatile long flags;
	point3f position;
	short field10;
	byte unknown12[2];
	real field14, field18;
	long field1c;
	short field20, field22, field24;
	byte unknown26[2];
	short field28, field2a, field2c, field2e;
	long field30, field34;
	real field38;
	short field3c, field3e;
	byte field40;
	byte unknown41[0x60 - 0x41];
	short field60;
};
bool function_1e11b0(long actor_index, bool active);
bool function_e58e0(long unit_index);
bool function_109e00(long object_index, vector3f *velocity, bool required);
void swarm_apply_impulse(long perception_index, vector3f const *velocity);

// @retail 0x1e0fe0
long function_1e0fe0(point3f const *point, long unit_index, long character_index, short mode)
{
	byte *object = *(byte **)(g_4e0300->data + (unit_index & 0xffff) * 12 + 8);
	short const *mode_reference = &mode;
	long squad_index = NONE;
	byte cleanup = false;
	s_actor_position_state placement;
	placement.position = *point;
	placement.field10 = NONE;
	placement.field14 = 0.0f;
	placement.field18 = 0.0f;
	placement.field1c = 2;
	short local_792ecd = *mode_reference;
	placement.field2e = local_792ecd > 0 ? local_792ecd : 3;
	long previous = *(long *)(object + 0x12c);
	if (previous != NONE)
	{
		byte *actor = (byte *)actor_get(previous);
		squad_index = *(long *)(actor + 0x30);
		cleanup = actor[0xc];
	}
	long result = function_1e0850(character_index, squad_index, (s_203780 const *)&placement, false);
	if (result != NONE)
	{
		byte *actor = (byte *)actor_get(result);
		if (*(long *)(actor + 0x30) == NONE)
		{
			*(short *)(actor + 0x2c) = g_510c54->field_2_3;
			actor[0x3c] = true;
			function_1e11b0(result, true);
		}
		actor[0xc] = cleanup;
		if (actor[7] && *(long *)(actor + 0x1c) != NONE)
		{
			dword mask = 1;
			byte *type_object = object;
			mask <<= type_object[0xaa];
			if ((mask & 1) && function_e58e0(unit_index))
			{
				vector3f velocity;
				if (function_109e00(unit_index, &velocity, true))
					swarm_apply_impulse(*(long *)(actor + 0x1c), &velocity);
			}
		}
	}
	return result;
}

// @retail 0x1e2930
void __stdcall function_1e2930(long object_index, long actor_index)
{
	long const *actor_reference = &actor_index;
	s_ai_object *object = ai_object_get(object_index);
	if (*(real *)(g_4e3b44[object->definition_index & 0xffff].bytes + 0xd0) > 0.0f)
		function_25d020(*actor_reference, object_index, 4, NONE, NONE, NONE);
}

void __stdcall function_b83b0(long object_index, bool flag);
void __stdcall function_b8460(long object_index, bool flag);
void __stdcall function_b8540(long object_index);
void __stdcall swarm_delete(long index);
void function_1e2a90(long actor_index);
bool actor_update_bsp_locations(long actor_index);
void function_203ed0(long actor_index, bool keep_count);
void function_203f60(long actor_index);

// @retail 0x1e35f0
bool function_1e35f0(long actor_index)
{
	bool actor_active = actor_get(actor_index)->unknown007;
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;
	if (actor_active && *(long *)((byte *)actor + 0x1c) == NONE)
	{
		long object_index = actor->unknown018;
		long const *other_field = (long *)((byte *)actor + 0x1c);
		volatile long other_index = *other_field;
		function_1e2a90(actor_index);
		if (object_index != NONE)
			function_b8540(object_index);
		else
		{
			long captured_index = other_index;
			if (captured_index != NONE)
				swarm_delete(captured_index);
		}
		result = false;
	}
	else
		*((byte *)actor + 0x506) = 0;
	if (*(short *)((byte *)actor + 0x3e) != g_4686c4 && !actor_update_bsp_locations(actor_index))
	{
		*(long *)((byte *)actor + 0x34) = actor->unknown030;
		function_203ed0(actor_index, false);
		function_203f60(actor_index);
		s_actor_view *current = actor_get(actor_index);
		if (current->unknown009)
		{
			current->unknown009 = false;
			*(long *)((byte *)current + 0x10) = g_510c54->game_time;
			--*(short *)((byte *)g_4f55d0 + 0x36a);
		}
		result = false;
	}
	*((byte *)actor + 6) = result;
	return result;
}

class c_1e2990
{
public:
	__declspec(noinline) void function_1e2990(bool preserve);
};

// @retail 0x1e2990
void c_1e2990::function_1e2990(bool preserve)
{
	s_actor_view *actor = actor_get((long)this);
	long object_index = actor->unknown018;
	long other_index = *(long *)((byte *)actor + 0x1c);
	function_1e2a90((long)this);
	if (object_index != NONE)
	{
		if (preserve)
		{
			function_b83b0(object_index, true);
			function_b8460(object_index, true);
		}
		else
			function_b8540(object_index);
	}
	else if (other_index != NONE)
		swarm_delete(other_index);
}

#include "unknown_0259a0.h"
#define g_4f55e0 (g_4f55dc[4])
real function_259a0(dword *seed);
long function_1469f0(real seconds);
void *character_grenade_settings_get(long character_index, short key);
long function_cbd50(long unit_index, short weapon_index);
void __stdcall function_c6f80(long unit_index, long ticks, long flags);
void function_101a10(long weapon_index, real fraction);
void function_1018b0(long weapon_index, short const *rounds);
void __stdcall function_1e1a00(long actor_index, bool value);
long function_1e1f20(long actor_index);
void *function_1e5240(long actor_index);
/* prepares an actor's unit and held weapons on detach: may set a drop delay,
   resets grenades, scales weapon age and ammo, bumps the clump counter, and
   clears the actor's active state */
// @retail 0x1e2a90
void function_1e2a90(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	byte *weapon_options = (byte *)function_1e5240(actor_index);
	if (actor->unknown084 == 4 && actor->unknown086 >= 3 && actor->unknown018 != NONE)
	{
		s_ai_object *unit = ai_object_get(actor->unknown018);
		s_record_pool *objects = g_4e0300;
		if ((unit->flags134 & 1) && *(signed char *)((byte *)unit + 0x1f5) > 0 &&
			(function_cbd50(actor->unknown018, ((s_ai_object_header *)objects->data)[actor->unknown018 & 0xffff].object->current_weapon) != NONE ||
			function_cbd50(actor->unknown018, *((signed char *)((s_ai_object_header *)objects->data)[actor->unknown018 & 0xffff].object + 0x213)) != NONE))
		{
			real probability;
			if (weapon_options)
			{
				probability = *(real *)(weapon_options + 0x58) < 0.1f ? 0.1f :
					(*(real *)(weapon_options + 0x58) > 0.6f ? 0.6f : *(real *)(weapon_options + 0x58));
			}
			else
				probability = 0.1f;
			if (actor->unknown225 || (*(short *)((byte *)actor + 0x722) > 0 &&
				*(real *)((byte *)actor + 0x764) < 3.0f))
			{
				real increased = probability * 4.0f;
				if (increased > 0.6f)
					increased = 0.6f;
				probability = probability > increased ? probability : increased;
			}
			if (probability > function_259a0(&g_4e7408->unknown0))
			{
				real delay;
				if (weapon_options && *(real *)(weapon_options + 0x5c) != 0.0f)
				{
					delay = *(real *)(weapon_options + 0x5c) < 0.8f ? 0.8f :
						(*(real *)(weapon_options + 0x5c) > 1.3f ? 1.3f : *(real *)(weapon_options + 0x5c));
				}
				else
					delay = function_259d0(&g_4e7408->unknown0, NULL, 0, 0.8f, 1.3f);
				long ticks = function_1469f0(delay);
				function_c6f80(actor->unknown018, (short)ticks, 0x210000);
				((byte *)unit)[0x1f5] = (byte)ticks;
			}
		}
	}
	if (actor->unknown018 != NONE)
	{
		s_ai_object *unit = ai_object_get(actor->unknown018);
		byte *grenade_options = (byte *)character_grenade_settings_get(actor->unknown054,
			unit->unknown23c);
		long weapons[2];
		for (long s = 0; s < 2; s++)
		{
			long const *unit_index = &actor->unknown018;
			s_record_pool *objects = g_4e0300;
			short slot = (&((s_ai_object_header *)objects->data)[*unit_index & 0xffff].object->current_weapon)[s];
			long weapon = NONE;
			if (slot != NONE)
				weapon = ((s_ai_object_header *)objects->data)[*unit_index & 0xffff].object->weapons[slot];
			weapons[s] = weapon;
		}
		if (!function_2ac270_get(9) &&
			(!g_4f55d0->unknown340 || (grenade_options &&
			*(real *)(grenade_options + 0x38) > function_x82e52f(&g_4e7408->unknown0, NULL, 0))))
			*(short *)((byte *)unit + 0x23e) = 0;
		if (weapon_options)
		{
			for (long i = 0; i < 2; i++)
			{
				if (weapons[i] != NONE)
				{
					if (*(real *)(weapon_options + 0x8c) > 0.0f || *(real *)(weapon_options + 0x90) > 0.0f)
					{
						real fraction = function_259d0(&g_4e7408->unknown0, NULL, 0,
							*(real *)(weapon_options + 0x8c), *(real *)(weapon_options + 0x90));
						if (g_4e6948->state == 1 && g_4f55e0)
							fraction *= 0.5f;
						function_101a10(weapons[i], fraction);
					}
					short minimum = *(short *)(weapon_options + 0x94);
					if (minimum > 0 || *(short *)(weapon_options + 0x96) > 0)
					{
						short upper = (short)(*(short *)(weapon_options + 0x96) + 1);
						short rounds[2];
						memset(rounds, 0, sizeof(rounds));
						rounds[0] = (short)((((upper - minimum) * random_next(&g_4e7408->unknown0)) >> 16) + minimum);
						if (g_4e6948->state == 1 && g_4f55e0)
							rounds[0] = (short)(rounds[0] * 0.5f);
						function_1018b0(weapons[i], rounds);
					}
				}
			}
		}
	}
	if (actor->unknown07c != NONE)
	{
		s_clump *clump = (s_clump *)element_502420_get(actor->unknown07c);
		clump->unknown3e++;
	}
	function_1e1a00(actor_index, 1);
}
