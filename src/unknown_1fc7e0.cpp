// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_1FC7E0.CPP: one tick of an actor's combat: its state (+0x6fe), its
   target, its aim and the firing outputs (+0x810, +0x820, +0x824) that
   function_1e4390 hands to the unit (see docs/unknown_1fc7e0.md) */

#include "unknown_11c920.h"
#include "globals.h"
#include "hud_messages.h"
#include "data_array.h"
#include "unknown_0259d0.h"
#include "unknown_0259a0.h"
#include "slot_handler.h"
#include "props.h"
#include "unknown_20fe20.h"
#include "unknown_1fb7e0.h"
#include "unknown_1e1f20.h"
#include "unknown_1e3920.h"
#include <math.h>
#include "vector_products.h"
#include "normalize3d.h"
#include "bit_vector.h"
#include "units.h"
#include "object_tag_definitions.h"

/* the actor (0x888 bytes) as its combat update reads it */
struct s_actor_combat_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x24 - 0x1c];
	short team;
	byte unknown026[0x7c - 0x26];
	long clump_object_index;
	byte unknown080[0x86 - 0x80];
	short alert_state;
	byte unknown088[0x223 - 0x88];
	bool unknown223;
	byte unknown224[0x229 - 0x224];
	bool unknown229;
	byte unknown22a[0x22c - 0x22a];
	point3f look_position;
	byte unknown238[0x264 - 0x238];
	bool unknown264;
	bool unknown265;
	byte unknown266;
	bool unknown267;
	byte unknown268[0x26c - 0x268];
	long unknown26c;
	byte unknown270[0x338 - 0x270];
	long prop_index;
	byte unknown33c[0x488 - 0x33c];
	bool unknown488;
	bool unknown489;
	byte unknown48a;
	bool unknown48b;
	bool unknown48c;
	byte unknown48d[0x490 - 0x48d];
	s_type_c3b527 unknown490;
	bool unknown4a0;
	bool unknown4a1;
	bool unknown4a2;
	byte unknown4a3[0x5d0 - 0x4a3];
	bool unknown5d0;
	byte unknown5d1[3];
	bool unknown5d4;
	byte unknown5d5[0x620 - 0x5d5];
	short value620;
	byte unknown622[0x6d0 - 0x622];
	bool unknown6d0;
	byte unknown6d1[0x6f8 - 0x6d1];
	bool aiming;
	byte unknown6f9[0x6fc - 0x6f9];
	word unknown6fc;
	short state;
	short timer;
	short unknown702;
	short shot_delay;
	short blocked_ticks;
	short special_cooldown;
	short unknown70a;
	bool special_pending;
	bool second_barrel;
	bool special_second_barrel;
	byte unknown70f;
	real blend;
	bool unknown714;
	byte unknown715[3];
	long unknown718;
	byte unknown71c[4];
	word unknown720;
	short target_type;
	union
	{
		long prop_reference;
		s_type_c3b527 point;
	} target;
	long target_ticks;
	bool unknown738;
	bool unknown739;
	bool unknown73a;
	bool unknown73b;
	bool unknown73c;
	byte unknown73d;
	short visibility;
	bool unknown740;
	byte unknown741[3];
	s_type_c3b527 aim_position;
	real target_distance;
	vector3f aim_direction;
	real aim_distance;
	s_type_c3b527 aim_base;
	point3f aim_point_base;
	vector3f aim_offset;
	vector3f aim_offset_step;
	point3f aim_point;
	bool unknown7a8;
	byte unknown7a9[3];
	real unknown7ac;
	vector3f unknown7b0;
	byte unknown7bc[0x7c4 - 0x7bc];
	short unknown7c4;
	byte unknown7c6[0x810 - 0x7c6];
	dword flags810;
	byte unknown814[0x820 - 0x814];
	real first_scale;
	real second_scale;
	byte unknown828[0x888 - 0x828];
};
typedef char assert_actor_combat_view_size[(sizeof(s_actor_combat_view) == 0x888) ? 1 : -1];

static inline s_actor_combat_view *actor_combat_get(long actor_index)
{
	return (s_actor_combat_view *)(g_4f55f0->data + (actor_index & 0xffff) * sizeof(s_actor_combat_view));
}

/* the unit object as the update reads it */
struct s_combat_unit_view
{
	long tag_index;
	byte unknown004[0x14 - 0x4];
	long parent_index;
	byte unknown018[0xaa - 0x18];
	byte type;
	byte unknown0ab[0x134 - 0xab];
	dword flags_134;
	byte unknown138[0x1fc - 0x138];
	short parent_seat_index;
	byte unknown1fe[0x2c4 - 0x1fe];
	real unknown2c4;
};

struct s_combat_weapon_object_view
{
	long tag_index;
	byte unknown004[0x16c - 0x4];
	word flags;
};

static inline s_combat_unit_view *combat_unit_get(long object_index)
{
	return (s_combat_unit_view *)((s_moving_object_header *)g_4e0300->data)[object_index & 0xffff].object;
}

/* a ramp of the blend factor per difficulty */
struct s_combat_ramp
{
	real start;
	real end;
	real seconds;
};

/* the character's entry for the weapon it holds (function_1e5280) */
struct s_combat_weapon_entry
{
	dword flags;
	byte unknown04[0xc - 0x4];
	real range;
	real minimum_range;
	byte unknown14[0x1c - 0x14];
	real unknown1c;
	byte unknown20[0x78 - 0x20];
	short special_mode;
	short type;
	real special_chance;
	real special_delay;
	byte unknown84[0x98 - 0x84];
	s_combat_ramp difficulty[3];
};

/* the character's entry for the unit's grenade type (function_1e5380) */
struct s_combat_grenade_entry
{
	byte unknown00[4];
	short grenade_type;
};

/* a barrel of the weapon definition */
struct s_combat_barrel
{
	byte unknown00[0x90];
	long projectile_definition_index;
};

/* the weapon definition's barrels */
struct s_combat_weapon_data
{
	byte unknown000[0x2d0];
	long barrel_count;
	s_combat_barrel *barrels;
};

/* the projectile definition (s_projectile_definition of projectiles.cpp) as the update reads it */
struct s_combat_projectile_definition
{
	byte unknown00[0xd0];
	real unknownd0;
};

struct s_combat_blend_values
{
	real field_0;
	real field_4;
	real field_8;
	real field_c;
	real field_10;
	real field_14;
	real field_18;
	real field_1c;
	real field_20;
	real field_24;
	real field_28;
	real field_2c;
	real field_30;
	real field_34;
	real field_38;
	real field_3c;
};

/* doubles the firing rate of enemies of team 1 in a campaign game */
#define g_4f55e9 (g_4f55dc[13])

struct s_type_67e06b;
struct s_combat_delay;
struct s_combat_wait_range;

long function_1e1fd0(long actor_index);
void *function_1e5380(long actor_index);
s_type_67e06b *function_1fe0e0(long actor_index);
void function_1e4220(long actor_index, bool enabled);
bool function_1e2030(long actor_index);
void function_1fc710(long actor_index, point3f *position);
bool function_255ce0(long arg_0);
short function_cdff0(long unit_index, short grenade_type);
short function_cccd0(long unit_index, short grenade_type, short delta);
bool function_1e4310(long actor_index);
void function_26b770(long clump_index);
long function_113da0(long unit_index);
bool function_e4020(long arg_159e6d);
real function_1e9720(short kind, short team);
bool function_1fdbf0(long actor_index, short type);
bool function_1fdce0(long arg_0, short arg_1);
bool function_200110(long arg_0, long arg_1, point3f *arg_2, s_type_c3b527 *arg_3);
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *collision);
bool function_1ffbd0(long actor_index, long weapon_index, short barrel_index,
	point3f const *origin, point3f const *target, bool flag, vector3f *direction,
	void *unknown0, void *unknown1, void *unknown2, void *unknown3);
bool function_1f50e0(long actor_index);
bool function_298b60(long actor_index);
bool function_298bc0(long actor_index);
void function_1fe120(long actor_index, vector3f *direction);
bool function_255d60(long arg_0, point3f const *arg_1, real arg_2, real arg_3, short *arg_4);
bool function_1fe1e0(long actor_index, real blend, s_combat_blend_values *out);
void function_1fed70(long actor_index, s_combat_wait_range const *range);
bool function_1fee20(long actor_index, s_combat_delay const *delay);
void function_1fe620(long arg_0, byte const *arg_1, byte const *arg_2);
real function_1e9700(short row);
real weapon_barrel_estimate_time_to_target(long weapon_index, short barrel_index, real distance);
real function_30bf0(vector3f *v);
bool function_1c8d20(long actor_index, long excluded_object, point3f const *origin,
	vector3f const *direction, long *blocking_index);
short __stdcall function_1c8df0(short arg_2, point3f const *arg_1, point3f const *arg_4, short arg_3,
	long arg_0, long arg_5, bool arg_6, bool arg_7, bool arg_8, long *arg_9);

#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= (1 << (bit))) : ((flags) &= ~(1 << (bit))))

/* one tick of the actor's combat: counts its timers down, picks and rates its
   target, decides whether it may fire and moves its firing state, blends the
   firing values, aims, and leaves the triggers and their scales for
   function_1e4390 */
// @retail 0x1fc7e0
void __stdcall function_1fc7e0(long actor_index)
{
	s_actor_combat_view *actor = actor_combat_get(actor_index);
	long weapon_index = function_1e1f20(actor_index);
	long secondary_weapon_index = function_1e1fd0(actor_index);
	s_combat_weapon_entry *settings = NULL;
	s_combat_weapon_data *weapon_definition = NULL;
	s_combat_grenade_entry *grenade_settings = (s_combat_grenade_entry *)function_1e5380(actor_index);
	s_combat_unit_view *unit = NULL;
	short next_state = NONE;
	bool fire = false;
	bool aim_blocked = false;
	bool target_changed = false;
	bool tracked = false;
	point3f origin;
	point3f aim_position;
	s_combat_blend_values values;

	if (actor->unit_index != NONE)
		unit = combat_unit_get(actor->unit_index);
	actor->unknown6fc = 0;
	if (actor->unknown5d0)
	{
		actor->unknown714 = true;
		actor->unknown720 = 0;
	}
	if (weapon_index != NONE)
	{
		s_combat_weapon_object_view *weapon = (s_combat_weapon_object_view *)combat_unit_get(weapon_index);

		weapon_definition = (s_combat_weapon_data *)function_1fe0e0(actor_index);
		settings = (s_combat_weapon_entry *)function_1e5280(actor_index, weapon->tag_index);
		if (field_bit_test(weapon->flags, 1))
			SET_FLAG(actor->unknown6fc, 0, true);
	}

	if (actor->unknown488)
		function_1e4220(actor_index, false);
	else if (actor->unknown4a1)
		function_1e4220(actor_index, true);
	else if (actor->unknown4a2)
		function_1e4220(actor_index, false);
	else
		function_1e4220(actor_index, actor->alert_state < 6);

	bool can_fire = function_1e2030(actor_index);

	if (actor->timer > 0)
		actor->timer--;
	if (actor->unknown702 > 0)
		actor->unknown702--;
	if (actor->shot_delay > 0)
		actor->shot_delay--;
	if (actor->special_cooldown > 0)
		actor->special_cooldown--;
	if (actor->target_type > 0)
		actor->target_ticks++;
	if (actor->value620 > 0)
		actor->value620--;

	if (unit && unit->parent_index != NONE && unit->parent_seat_index != NONE &&
		field_bit_test(*(dword const *)&((s_unit_seat_definition *)((s_unit_definition *)g_4e3b44[combat_unit_get(unit->parent_index)->tag_index & 0xffff].bytes)->unit.seats.address)
			[unit->parent_seat_index].flags, 12) &&
		field_bit_test(combat_unit_get(actor->unit_index)->flags_134, 25))
	{
		actor->target_type = 0;
		function_1fb7e0(0x38, actor_index, NULL, NONE, NONE);
	}
	else if (actor->state != 2)
	{
		short target_type = 0;

		if (actor->unknown488)
		{
			if (actor->unknown48c)
				target_type = 2;
			else if (actor->prop_index != NONE)
				target_type = 1;
		}
		if (target_type != actor->target_type)
			target_changed = true;
		else if (target_type == 1)
			target_changed = actor->prop_index != actor->target.prop_reference;
		else if (target_type == 2)
			target_changed = function_210a30(&actor->target.point, &actor->unknown490) > 0.25f;
		if (target_changed)
			actor->target_ticks = 0;
		actor->target_type = target_type;
		if (target_type == 1)
			actor->target.prop_reference = actor->prop_index;
		else if (target_type == 2)
			actor->target.point = actor->unknown490;
	}

	actor->unknown740 = false;
	function_1fc710(actor_index, &origin);

	if (actor->unknown7c4 > 0)
	{
		if (function_255ce0(actor_index))
		{
			if (grenade_settings && function_cdff0(actor->unit_index, grenade_settings->grenade_type) == 0)
				function_cccd0(actor->unit_index, grenade_settings->grenade_type, 1);
			if (function_1e4310(actor_index))
			{
				function_1fb7e0(0x1c, actor_index, NULL, NONE, NONE);
				function_26b770(actor->clump_object_index);
				actor->unknown7c4 = 0;
				fire = false;
			}
			else
			{
				actor->unknown7c4--;
			}
		}
		else
		{
			actor->unknown7c4--;
		}
	}
	else if (actor->value620 <= 0 && function_1e2030(actor_index) && !actor->unknown6d0 &&
		(byte)function_113da0(actor->unit_index) && (actor->unknown26c == NONE || !actor->unknown5d4) &&
		(!unit || unit->type != 0 || !function_e4020(actor->unit_index)))
	{
		if (actor->state == 4)
		{
			fire = true;
		}
		else if (!actor->unknown223 && settings &&
			(!unit || actor->unknown267 || !(settings->flags & 2) || !(1.0f > unit->unknown2c4)))
		{
			if (settings->special_mode > 0 && actor->state != 2 && actor->special_cooldown <= 0 && actor->unknown70a <= 0)
			{
				bool allowed = true;

				function_1e9720(0x12, actor->team);
				switch (settings->special_mode)
				{
				case 1:
					function_1e9720(0x11, actor->team);
					if (weapon_definition->barrel_count <= 0)
						allowed = false;
					break;
				case 2:
					allowed = weapon_definition->barrel_count > 1;
					break;
				}
				if (allowed && function_1fdbf0(actor_index, settings->type))
				{
					real delay = function_259d0(&g_4e7408->unknown0, __FILE__, __LINE__, 0.0f, 1.5f) + settings->special_delay;
					real roll = function_259a0(&g_4e7408->unknown0);

					actor->special_cooldown = (short)function_1469f0(delay);
					if (settings->special_chance > roll && function_1fdce0(actor_index, settings->type))
					{
						if (settings->type == 3)
							actor->unknown70a = 3;
						switch (settings->special_mode)
						{
						case 1:
							actor->special_pending = true;
							break;
						case 2:
							actor->special_second_barrel = true;
							break;
						}
					}
				}
			}

			if (actor->target_type > 0)
			{
				long interval = real_to_long((real)g_510c54->field_2_3 * 0.33f);

				if (actor->target_type == 1)
				{
					long prop_index = actor->target.prop_reference;
					s_prop_datum *prop = prop_ref_get(prop_index);
					s_type_5cfb45 *prop_state = function_25d690(prop);
					s_type_f95cd3 *prop_view = function_25d740((s_prop_node *)prop);

					actor->target_distance = prop->unknown28;
					function_200110(actor_index, prop_index, &aim_position, &actor->aim_position);
					tracked = true;
					if (prop_view)
						actor->visibility = prop_view->unknown06;
					else if (actor->target_ticks % interval == 0)
						actor->visibility = function_1c8df0(NONE, &actor->look_position, &aim_position, NONE, NONE, 0, false,
							actor->unknown26c != NONE, true, NULL);
					actor->unknown739 = prop_state->unknown69;
					actor->unknown73c = true;
					if (prop_state->location.cluster_index != NONE)
						actor->unknown73c = !TEST_FIELD_BIT(g_4e6948->active_clusters[prop_state->location.cluster_index >> 5] & (1 << (prop_state->location.cluster_index & 31)));
				}
				else
				{
					actor->aim_position = actor->target.point;
					actor->target_distance = function_210ac0(&actor->target.point, &actor->look_position);
					actor->unknown739 = false;
					actor->unknown73c = false;
					function_210850(&actor->aim_position, &aim_position);
					tracked = true;
					if (actor->target_ticks % interval == 0)
						actor->visibility = function_1c8df0(NONE, &actor->look_position, &aim_position, NONE, NONE, 0, false,
							actor->unknown26c != NONE, true, NULL);
				}
				actor->unknown73a = false;
				actor->unknown73b = actor->unknown489 && settings->unknown1c > 0.0f;
				if (!function_1ffbd0(actor_index, weapon_index, 0, &origin, &aim_position, false, &actor->aim_direction, NULL,
					&actor->aim_distance, NULL, NULL))
				{
					actor->target_type = 0;
				}
			}
			if (actor->target_type != 0 && !actor->unknown73c && (actor->unknown48b || actor->unknown702 <= 0) &&
				!function_1f50e0(actor_index) && (actor->unknown48b || !actor->unknown264 || actor->unknown229) &&
				!actor->unknown739 && !actor->unknown265 && actor->aiming &&
				(actor->unknown48c || (function_298b60(actor_index) && function_298bc0(actor_index))))
			{
				if (actor->state == 2)
				{
					fire = true;
				}
				else
				{
					short visibility = actor->visibility;

					actor->unknown738 = visibility == 0 || visibility == 1;
					if ((actor->unknown4a0 || actor->unknown738 || actor->unknown73b) &&
						(actor->unknown48b || !can_fire || !(actor->target_distance >= settings->range)) &&
						(actor->unknown48b || !can_fire || !(settings->minimum_range >= actor->target_distance)))
					{
						real tolerance;
						vector3f forward;

						fire = true;
						actor->unknown740 = true;
						if (1.5f > actor->target_distance)
							tolerance = actor->target_distance * 0.17526217f + 0.70710677f;
						else
							tolerance = 0.97f;
						function_1fe120(actor_index, &forward);
						if (tolerance > dot3f(&forward, &actor->aim_direction))
							aim_blocked = true;
					}
					else
					{
						fire = false;
					}
				}
			}
			else
			{
				fire = false;
			}
		}
		else
		{
			fire = false;
		}
		if (fire && actor->target_type > 0 && tracked && weapon_definition->barrel_count > 0)
		{
			s_combat_barrel *barrel = weapon_definition->barrels;

			if (barrel->projectile_definition_index != NONE)
			{
				real radius = ((s_combat_projectile_definition *)g_4e3b44[barrel->projectile_definition_index & 0xffff].bytes)->unknownd0;

				if (radius > 0.0f && function_255d60(actor_index, &aim_position, 0.0f, radius + 1.0f, NULL))
					fire = false;
			}
		}
	}
	else
	{
		fire = false;
	}
	if (!fire)
		actor->state = 0;

	switch (actor->state)
	{
	case 0:
		if (fire)
			next_state = 1;
		break;
	case 1:
	case 3:
		if (!aim_blocked && actor->timer == 0)
			next_state = 2;
		break;
	case 2:
		if (actor->timer == 0)
			next_state = 3;
		break;
	case 4:
		if (actor->timer == 0)
			next_state = 0;
		break;
	}

	if (settings)
	{
		short difficulty = g_4e6948->state == 1 ? g_4e6948->difficulty : 1;
		s_combat_ramp *ramp;

		switch (difficulty)
		{
		case 2:
			ramp = &settings->difficulty[1];
			break;
		case 3:
			ramp = &settings->difficulty[2];
			break;
		default:
			ramp = &settings->difficulty[0];
			break;
		}
		if (!target_changed && actor->state != 1 && actor->state != 4 && actor->state != 0)
			actor->blend += (ramp->end - ramp->start) / ((real)g_510c54->field_2_3 * ramp->seconds);
		else
			actor->blend = ramp->start;
		actor->blend = PIN(actor->blend, 0.0f, ramp->end);
		if (!function_1fe1e0(actor_index, actor->blend, &values))
		{
			if (actor->state != 0)
				next_state = 0;
			else
				next_state = NONE;
		}
	}

	if (next_state != NONE)
	{
		switch (next_state)
		{
		case 1:
			if (!function_1fee20(actor_index, (s_combat_delay const *)settings) && !aim_blocked)
			{
				next_state = 2;
				function_1fe620(actor_index, (byte const *)&values, (byte const *)settings);
			}
			break;
		case 2:
			function_1fe620(actor_index, (byte const *)&values, (byte const *)settings);
			break;
		case 3:
			function_1fed70(actor_index, (s_combat_wait_range const *)&values);
			break;
		}
		actor->state = next_state;
	}

	if (settings)
	{
		bool fire_primary = false;
		bool fire_secondary = false;

		actor->unknown7a8 = false;
		if (actor->state == 4)
		{
			fire_primary = true;
			actor->unknown718 = NONE;
		}
		else if (actor->state == 2)
		{
			long excluded_object = NONE;
			long blocking_index;
			vector3f to_aim;
			vector3f direction;
			real distance_squared;
			real distance;

			function_210850(&actor->aim_base, &actor->aim_point_base);
			if (actor->target_type == 1)
			{
				s_type_5cfb45 *prop_state = function_25d690(prop_ref_get(actor->target.prop_reference));

				excluded_object = prop_state->unknown40;
				real tracking = function_1e9700(0xf) + values.field_4;

				if (MIN(1.0f, tracking) > 0.0f && !actor->unknown73b)
				{
					point3f base;
					point3f position;
					vector3f change;

					function_210850(&actor->aim_base, &base);
					function_200110(actor_index, actor->target.prop_reference, &position, NULL);
					vector3d_from_points3d(&base, &position, &change);
					point_offset_along_vector(&actor->aim_point_base, &change, values.field_4, &actor->aim_point_base);
				}
				if (MIN(1.0f, values.field_8) > 0.0f)
				{
					vector3f lead;

					vector3f_scale(&prop_state->velocity,
						weapon_barrel_estimate_time_to_target(weapon_index, actor->second_barrel ? 1 : 0, actor->aim_distance), &lead);
					point_offset_along_vector(&actor->aim_point_base, &lead, values.field_8, &actor->aim_point_base);
				}
			}
			vector3f_add(&actor->aim_offset_step, &actor->aim_offset, &actor->aim_offset);
			vector3f_add((vector3f *)&actor->aim_point_base, &actor->aim_offset, (vector3f *)&actor->aim_point);
			if (actor->second_barrel)
				function_1fc710(actor_index, &origin);
			vector3d_from_points3d(&origin, &actor->aim_point, &to_aim);
			distance_squared = to_aim.i * to_aim.i + to_aim.j * to_aim.j + to_aim.k * to_aim.k;
			if (settings->minimum_range * settings->minimum_range > distance_squared)
			{
				vector3f push;

				vector3d_from_points3d(&origin, &actor->aim_point, &push);
				if (function_30bf0(&push) > 0.0f)
				{
					point3f *aim_point = &actor->aim_point;
					real amount = settings->minimum_range - sqrt(distance_squared);

					aim_point->x += push.i * amount;
					aim_point->y += push.j * amount;
					aim_point->z += push.k * amount;
				}
			}
			function_1ffbd0(actor_index, weapon_index, actor->second_barrel ? 1 : 0, &origin, &actor->aim_point, actor->unknown73a,
				&actor->unknown7b0, NULL, NULL, &distance, &aim_blocked);
			actor->unknown7a8 = !aim_blocked;
			if (actor->unknown7a8)
				actor->unknown7ac = distance;
			vector3d_from_points3d(&origin, &actor->aim_point, &direction);
			if (function_1c8d20(actor_index, excluded_object, &origin, &direction, &blocking_index))
			{
				actor->blocked_ticks = 0;
				if (actor->second_barrel)
					fire_secondary = true;
				else
					fire_primary = true;
			}
			else
			{
				if (actor->blocked_ticks < g_510c54->field_2_3 * 60)
					actor->blocked_ticks++;
				actor->timer++;
			}
		}

		bool triggered = false;
		bool secondary = false;
		real primary = 0.0f;

		if (fire_primary)
		{
			real rate = values.field_0;

			if (g_4e6948->state == 1 && g_4f55e9 && team_is_enemy(1, actor->team))
				rate = values.field_0 * 2.0f;
			if (actor->special_pending)
			{
				actor->special_pending = false;
			}
			else if (0.0001f > rate)
			{
				triggered = true;
				primary = 1.0f;
			}
			else if (actor->shot_delay == 0)
			{
				short ticks;

				triggered = true;
				primary = 1.0f;
				ticks = (short)function_1469f0(1.0f / rate);
				actor->shot_delay = MAX(2, ticks);
			}
		}
		else if (fire_secondary)
		{
			if (actor->special_pending)
				actor->special_pending = false;
			else
				secondary = true;
		}
		else if (actor->special_pending)
		{
			triggered = true;
			primary = 1.0f;
		}
		SET_FLAG(actor->flags810, 16, triggered);
		actor->first_scale = primary;
		SET_FLAG(actor->flags810, 17, secondary);
		if (secondary_weapon_index != NONE)
		{
			SET_FLAG(actor->flags810, 21, triggered);
			actor->second_scale = primary;
			SET_FLAG(actor->flags810, 22, secondary);
		}
	}
}
