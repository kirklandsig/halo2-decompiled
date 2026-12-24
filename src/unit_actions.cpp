// @flags /O2 /arch:SSE /Gr
/* What a unit does when it gets a request: the handlers of the request types in
   g_unit_request_definition_table (src/unit_request_dispatch.cpp). They reload, switch, drop and trade
   weapons, throw grenades, strike in melee, get in and out of vehicles, and make bipeds climb, take cover,
   fly and leap. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "effects.h"
#include "object_markers.h"
#include "data_array.h"
#include "animation_playback_sampling.h"
#include "animation_state.h"
#include "animation_graph_lookups.h"
#include "unit_requests.h"
#include "units.h"
#include "matrix_transform.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "point2f_normalize.h"
#include "havok_components.h"
#include "bit_vector.h"
#include "local_players.h"
#include "game_engine_events.h"
#include "impacts.h"
#include "object_tag_definitions.h"
#include "unit_weapon_views.h"
#include <math.h>
#include <string.h>

#ifndef NUMBEROF
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))
#endif

/* what a unit keeps for its actions; times are in ticks */
struct s_unit_actions
{
	long flags; /* 1 the vehicle exit is hurried, 2 wakes the rider and sets vitality bit 5 */
	dword active[2]; /* a bit for each request type under way */
	byte grenade_state; /* 0 idle, 1 waiting for grenade, 2 in hand, 3 released or unavailable */
	bool grenade_cancelled;
	char grenade_throw_count;
	char grenade_throw_maximum; /* when the grenade leaves the hand */
	long grenade_projectile_index;
	short grenade_type;
	char point_mode; /* the way an obstacle is smashed: 0 ahead, 1 left, 2 right */
	byte unknown17;
	long point_target; /* the obstacle */
	short point_ticks; /* until the blow */
	short hoist_ticks;
	vector3f leap_target;
	long melee_name;
	byte melee_flags;
	char melee_damage_scale; /* read unsigned, 0xff for the full scale */
	char melee_counter; /* since the attack began */
	char melee_damage_ticks; /* when the blow falls, or NONE */
	char melee_end_ticks; /* when the next attack may start, or NONE */
	char melee_ticks; /* when the attack is over */
	short pose_mode; /* 0 none, 1 climb, 2 vault, 3 takeoff, 4 landing, 5 perch, 6 cover, 7 peek from cover */
	short surprise_ticks; /* until a squad member comes out of the vehicle */
	short surprise_value; /* the squad */
	short surprise_type; /* the squad's placement */
	short flinch_ticks; /* until the flinch checks for weapon loss */
	bool weapon_planted;
};

/* the fields of a unit that the actions read; weapons and other objects are read through it too */
struct s_unit_action_unit
{
	long definition_index;
	dword object_flags;
	byte unknown008[0x14 - 0x8];
	long parent_object_index;
	byte unknown018[0x70 - 0x18];
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	byte unknown094[0xaa - 0x94];
	byte object_type;
	byte unknown0ab[0xb4 - 0xab];
	long havok_component_index;
	byte unknown0b8[0xc0 - 0xb8];
	word havok_state_flags;
	byte unknown0c2[0xd4 - 0xc2];
	long replication_entity_index;
	byte unknown0d8[0x10a - 0xd8];
	word vitality_state_flags;
	byte unknown10c[0x12a - 0x10c];
	short animation_state_offset;
	long actor_index;
	byte unknown130[0x134 - 0x130];
	dword state_flags;
	short team;
	byte unknown13a[2];
	long player_index;
	byte unknown140[0x168 - 0x140];
	vector3f aim_direction;
	byte unknown174[0x1fc - 0x174];
	short seat_index;
	byte unknown1fe[0x212 - 0x1fe];
	union
	{
		struct { char current_weapon_index; char current_secondary_weapon_index; };
		char current_weapon_indices[2];
	};
	byte unknown214[2];
	char weapon_slots[2];
	long weapon_object_indices[4];
	long weapon_ready_times[4];
	byte unknown238[0x23c - 0x238];
	char current_grenade_index;
	byte unknown23d;
	char grenade_counts[4];
	byte unknown242[0x33e - 0x242];
	short animation_control_offset;
	byte unknown340[0x344 - 0x340];
	short actions_size;
	short actions_offset;
};

struct s_unit_action_header
{
	byte unknown00[2];
	byte flags;
	byte type;
	byte unknown04[4];
	s_unit_action_unit *unit;
};

/* the names a unit's animation was looked up by; state_name is the mode */
struct s_unit_action_animation_state
{
	byte unknown00[0x70];
	long state_name;
	long action_name;
	byte unknown78[4];
	long field_7c;
};

/* the handlers of a request type; all but perform may be NULL */
typedef bool (__stdcall *t_unit_request_proc)(long unit_index, s_unit_request *request);
typedef bool (__stdcall *t_unit_request_update_proc)(long unit_index, long type);
typedef void (__stdcall *t_unit_request_end_proc)(long unit_index, long type);

struct s_unit_request_definition
{
	t_unit_request_proc perform; /* starts the action, or refuses it */
	t_unit_request_update_proc update; /* runs each tick; the action ends when it returns false */
	t_unit_request_end_proc finished; /* at the end of the action's animation */
	t_unit_request_end_proc interrupted; /* when something else breaks the action off */
};

extern s_unit_request_definition *g_unit_request_definition_table[60];

#define UNIT_ACTION_UNIT_GET(index) (((s_unit_action_header *)g_object_headers->data)[(index) & 0xffff].unit)
#define UNIT_ACTION_HEADER_GET(index) (&((s_unit_action_header *)g_object_headers->data)[(index) & 0xffff])
#define UNIT_ACTIONS_GET(unit) ((s_unit_actions *)((byte *)(unit) + (unit)->actions_offset))
#define UNIT_ACTION_ANIMATION_STATE_GET(unit) \
	((s_unit_action_animation_state *)((byte *)(unit) + (unit)->animation_state_offset))
#define UNIT_ACTION_ACTIVE(actions, type) (((actions)->active[(type) >> 5] >> ((type) & 0x1f)) & 1)

bool unit_action_active(long unit_index, long action_type);
void simulation_entity_mark_changed(long index, dword mask);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_wake_with_parents(long object_index);
void object_request_late_update(long object_index);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
bool unit_animation_is_seat_entry(long unit_index);
void unit_cause_area_damage(long unit_index, short type);
byte unit_animation_has_overlay(long object_index, long name, long unknown);
bool unit_animation_has_action(long object_index, long name, long unknown);
bool unit_animation_get_current_names(long object_index, long *first, long *second);
bool __stdcall unit_animation_blocks_new_action(long unit_index);
long unit_inventory_weapon_index(long unit_index, short weapon_index);
bool weapon_reload_and_reset_triggers(long weapon_index, long magazine_index);
void unit_zoom_cancel(long unit_index, bool keep_weapon_zoom);
bool weapon_is_starting_staged_reload(long weapon_index, short magazine_index);

bool __stdcall unit_animation_play_name(long unit_index, long name, real blend, c_animation_channel **channel, long mode);
bool weapon_magazine_is_busy(long object_index, long slot_index);
void weapon_finish_late_reloads(long weapon_index);
void __stdcall unit_action_restore_after_pose(long unit_index, long state_name, long action_name);

/* the weapon in a unit's first or second hand, or NONE */
PRIVATE inline long unit_action_weapon_get(s_unit_action_unit *unit, bool secondary)
{
	char index = secondary ? unit->current_secondary_weapon_index : unit->current_weapon_index;
	long weapon_index = NONE;

	if (index != NONE)
		weapon_index = unit->weapon_object_indices[index];
	return weapon_index;
}

/* the same with the number of the hand, 0 or 1 */
PRIVATE inline long unit_action_hand_weapon_get(s_unit_action_unit *unit, long hand)
{
	short index = (&unit->current_weapon_index)[hand];
	long weapon_index = NONE;

	if (index != NONE)
		weapon_index = unit->weapon_object_indices[index];
	return weapon_index;
}

/* Ends an action: calls its finished handler, even if it was not active, then clears its bit. */
// @retail 0xe6960
void unit_action_finish(long unit_index, long type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	s_unit_request_definition *definition = g_unit_request_definition_table[type];

	if (definition->finished)
		definition->finished(unit_index, type);
	actions->active[type >> 5] &= ~(1 << (type & 0x1f));
}

/* Breaks an action off: calls its interrupted handler, even if it was not active, then clears its bit. */
// @retail 0xe69c0
void unit_action_interrupt(long unit_index, long type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	s_unit_request_definition *definition = g_unit_request_definition_table[type];

	if (definition->interrupted)
		definition->interrupted(unit_index, type);
	actions->active[type >> 5] &= ~(1 << (type & 0x1f));
}

/* Handles the events of a unit's animations. active has a bit for each kind of event just passed and keep for
   each kind still ahead; bit 0 is a blow. A melee animation strikes while action 26 runs and ends it with its
   last blow. 0x90006b2 (a landing) and 0xc0006b3 (the melee flurry) damage what is around the unit. */
// @retail 0xe6a20
void unit_action_on_animation_event(long unit_index, long name, long active, long keep)
{
	/* Written this way to match the original's code. */
	long const *active_reference = &active;
	if (active & 1)
	{
		switch (name)
		{
		case 0x90006b2:
			unit_cause_area_damage(unit_index, 1);
			break;
		case 0xc0006b3:
			unit_cause_area_damage(unit_index, 2);
			break;
		case 0x500000a:
		case 0xa000040:
		case 0xa0005b9:
		case 0xb0005b2:
		case 0xc000073:
		case 0xc000075:
		case 0xc000077:
		case 0xc0006cd:
		case 0xe000038:
		case 0xe00067d:
		case 0x11000074:
		case 0x11000076:
		case 0x140005b3:
			if (TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index)), 0x1a)))
			{
				unit_cause_area_damage(unit_index, 0);
				if (!(keep & 1))
					unit_action_finish(unit_index, 0x1a);
			}
			break;
		}
	}
}

void unit_action_on_animation_end(long unit_index, long name, long *state_name, long *action_name);

/* a unit's pose mode, in a struct to match the original's code */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
PRIVATE s_unit_action_state unit_action_get_pose_mode(long unit_index);

/* Runs when an animation of a unit has ended: finishes its action and gives the mode and the action to play
   next (0x7000101 keeps the present one). state_name and action_name are NULL for an overlay. A weapon that
   has finished overheating (0xb00006d, 0x1000067e) goes on to the animation of an overheated one. */
// @retail 0xe6b00
void unit_action_on_animation_end(long unit_index, long name, long *state_name, long *action_name)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long next_state = 0x7000101;
	long next_action = 0x7000101;

	if (state_name)
		next_state = *state_name;
	if (action_name)
		next_action = *action_name;

	if (unit_animation_is_seat_entry(unit_index))
	{
		long current = UNIT_ACTION_ANIMATION_STATE_GET(unit)->state_name;

		if (current == 0x110001b4 || current == 0x120001b5 || current == 0xc0006c3)
		{
			unit_action_finish(unit_index, 0x24);
			next_state = 0x7000101;
			next_action = 0x400000c;
		}
		else if (current == 0x5000281)
		{
			unit_action_finish(unit_index, 0x2a);
			next_action = 0x800001e;
			next_state = 0x6000086;
		}
		else if (current == 0x5000534)
		{
			unit_action_finish(unit_index, 0x2b);
			next_action = 0x400000c;
			next_state = 0x6000086;
		}
		else if (current == 0xf000545 || current == 0x10000546 || current == 0x11000555 || current == 0x12000547)
		{
			unit_action_finish(unit_index, 0x2d);
			next_state = 0x7000101;
			next_action = 0x400000c;
		}
		else
		{
			unit_action_finish(unit_index, 0x1c);
		}
	}
	else
	{
		switch (name)
		{
		case 0x400069d:
			unit_action_finish(unit_index, 0x2f);
			next_state = 0x6000086;
			next_action = 0x400000c;
			break;
		case 0x400004a:
		{
			if (unit_action_get_pose_mode(unit_index).value != 0)
			{
				if (TEST_FIELD_BIT((actions->active[1] >> 8) & 1))
				{
					unit_action_finish(unit_index, 0x28);
					next_state = 0x6000542;
					next_action = 0x400000c;
				}
				else if (TEST_FIELD_BIT((actions->active[1] >> 14) & 1))
				{
					unit_action_finish(unit_index, 0x2e);
					next_state = 0x6000086;
					next_action = 0x400000c;
				}
				else
				{
					unit_action_finish(unit_index, 0x27);
					next_state = 0x6000086;
					next_action = 0x800001e;
				}
			}
			else
			{
				unit_action_finish(unit_index, 0x1d);
				next_state = 0x6000086;
				next_action = 0x800001e;
			}
			break;
		}
		case 0x50000c3:
			unit_action_finish(unit_index, 0x1f);
			break;
		case 0x60000cc:
			unit_action_finish(unit_index, 0x22);
			next_state = 0x50000cb;
			next_action = 0x400000c;
			break;
		case 0x60000cd:
			unit_action_finish(unit_index, 0x23);
			next_state = 0x6000086;
			next_action = 0x800001e;
			break;
		case 0x60006ac:
			unit_action_finish(unit_index, 0x35);
			next_state = 0x6000086;
			next_action = 0x400000c;
			break;
		case 0x7000543:
			unit_action_finish(unit_index, 0x2c);
			next_state = 0x6000542;
			next_action = 0x400000c;
			break;
		case 0x8000025:
			unit_action_finish(unit_index, 8);
			break;
		case 0x80000c4:
			unit_action_finish(unit_index, 0x20);
			break;
		case 0x800061e:
			next_action = 0x400000c;
			next_state = 0x7000101;
			break;
		case 0xa00003e:
			unit_action_finish(unit_index, 0x30);
			next_action = 0xd00003f;
			break;
		case 0xa000066:
			unit_request_by_type(unit_index, 0x37);
			break;
		case 0xb00006d:
			unit_request_by_type(unit_index, 0x37);
			break;
		case 0xd000539:
			unit_action_finish(unit_index, 0x12);
			break;
		case 0xe00003b:
		case 0xf00003a:
			unit_action_finish(unit_index, 0x31);
			next_action = 0x400000c;
			next_state = 0x6000086;
			break;
		case 0xf00067f:
			unit_request_by_type(unit_index, 0x3a);
			break;
		case 0x1000067e:
			unit_request_by_type(unit_index, 0x3a);
			break;
		}
	}

	/* a weapon of reload style 3 plays the overheated animation after a shot of its second barrel */
	if (name == 0x6000007)
	{
		s_record_pool *objects = g_object_headers;
		long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), 0);

		if (weapon_index != NONE &&
			*(short *)(g_tag_instances[((s_unit_action_header *)objects->data)[weapon_index & 0xffff].unit->definition_index & 0xffff].bytes + 0x292) == 3)
		{
			unit_request_by_type(unit_index, 0x37);
		}
	}
	else if (name == 0xb00053f)
	{
		s_record_pool *objects = g_object_headers;
		long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), 1);

		if (weapon_index != NONE &&
			*(short *)(g_tag_instances[((s_unit_action_header *)objects->data)[weapon_index & 0xffff].unit->definition_index & 0xffff].bytes + 0x292) == 3)
		{
			unit_request_by_type(unit_index, 0x3a);
		}
	}

	if (state_name)
		*state_name = next_state;
	if (action_name)
		*action_name = next_action;
}

/* Drops all actions of a unit without calling their handlers, and returns it to its idle animation. */
// @retail 0xe6f90
void unit_action_reset(long unit_index)
{
	unit_action_restore_after_pose(unit_index, 0x6000086, 0x400000c);

	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));

	memset(actions->active, 0, sizeof(actions->active));
	actions->pose_mode = 0;
}

/* Tells whether a unit has an animation in its present mode. With alternate given, a unit in mode 0x6000085
   may also have it in mode 0x6000086; alternate then tells that it was found there. */
// @retail 0xe7020
bool unit_action_animation_has_requested(long unit_index, bool *alternate, long name)
{
	bool result = false;

	if (alternate)
		*alternate = false;
	if (unit_animation_has_overlay(unit_index, 0x7000101, name))
	{
		result = true;
	}
	else if (unit_animation_has_action(unit_index, 0x7000101, name))
	{
		result = true;
	}
	else if (alternate)
	{
		long first;
		long second;

		if (unit_animation_get_current_names(unit_index, &first, &second) && first == 0x6000085 &&
			(unit_animation_has_overlay(unit_index, 0x6000086, name) || unit_animation_has_action(unit_index, 0x6000086, name)))
		{
			result = true;
			*alternate = true;
		}
	}
	return result;
}

/* Returns the pose mode of a unit; s_unit_actions lists the values. */
// @retail 0xe70b0
PRIVATE s_unit_action_state unit_action_get_pose_mode(long unit_index)
{
	return s_unit_action_state(UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index))->pose_mode);
}

/* Starts to reload a magazine of the weapon in a hand and breaks off a melee attack for it. Refused while an
   animation or a grenade throw blocks it, or a ride shakes the unit too hard (state flag 25). For a reload
   that loads rounds in several steps no animation starts here. */
// @retail 0xe7110
bool unit_action_start_magazine_reload(long unit_index, long secondary, long magazine_index)
{
	bool result = false;
	long action_type;
	long mode;
	long name;

	if (!secondary)
	{
		action_type = 8;
		mode = 0;
		name = 0x8000002 + (magazine_index != 0);
	}
	else
	{
		action_type = 0x12;
		mode = 3;
		name = 0xd00053a + (magazine_index != 0);
	}

	if (!unit_animation_blocks_new_action(unit_index))
	{
		s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

		if (!(TEST_FIELD_BIT((unit->state_flags >> 25) & 1) ||
			TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(unit), 0x16))))
		{
			if (unit_action_active(unit_index, action_type) &&
				unit_inventory_weapon_index(unit_index, unit->weapon_slots[secondary]) != NONE)
			{
				unit_action_interrupt(unit_index, action_type);
			}
			unit_action_interrupt(unit_index, 0x1a);
			unit_action_interrupt(unit_index, 0x1b);

			long weapon_index = unit_inventory_weapon_index(unit_index, (&UNIT_ACTION_UNIT_GET(unit_index)->current_weapon_index)[secondary]);

			if (weapon_index != NONE && weapon_reload_and_reset_triggers(weapon_index, magazine_index))
			{
				unit_zoom_cancel(unit_index, 0);
				if (!weapon_is_starting_staged_reload(weapon_index, (short)magazine_index))
					unit_animation_play_name(unit_index, name, 0.267f, NULL, mode);
				result = true;
			}
		}
	}
	return result;
}

/* Reloads the first or second magazine of the weapon in the first hand (types 0, 1) or second (10, 11). */
// @retail 0xe7280
bool __stdcall unit_action_weapon_reload(long unit_index, s_unit_request *request)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	bool result = false;
	long secondary = request->type > 1;
	long magazine_index;

	switch (request->type)
	{
	case 0:
	case 10:
		magazine_index = 0;
		break;
	case 1:
	case 11:
		magazine_index = 1;
		break;
	default:
		__assume(0);
	}
	if (unit_action_start_magazine_reload(unit_index, secondary, magazine_index))
	{
		actions->active[request->type >> 5] |= 1 << (request->type & 0x1f);
		result = true;
	}
	return result;
}

// Keeps the reload active while the selected magazine is reloading or chambering.
// @retail 0xe7320
bool __stdcall unit_action_weapon_reload_update(long unit_index, long type)
{
	bool result = false;
	long weapon_index;
	long slot_index;

	if (type > 1)
		weapon_index = unit_inventory_weapon_index(unit_index, UNIT_ACTION_UNIT_GET(unit_index)->current_secondary_weapon_index);
	else
		weapon_index = unit_inventory_weapon_index(unit_index, UNIT_ACTION_UNIT_GET(unit_index)->current_weapon_index);

	switch (type)
	{
	case 0:
	case 10:
		slot_index = 0;
		break;
	case 1:
	case 11:
		slot_index = 1;
		break;
	default:
		__assume(0);
	}
	if (weapon_index != NONE)
		result = weapon_magazine_is_busy(weapon_index, (short)slot_index);
	return result;
}

// Stops all reloads in that hand. A single-stage reload past halfway to its load event still adds rounds.
// The same test passes if both load timers are NONE.
// @retail 0xe73c0
void __stdcall unit_action_weapon_reload_interrupted(long unit_index, long type)
{
	long weapon_index;

	if (type > 1)
		weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), 1);
	else
		weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), 0);
	if (weapon_index != NONE)
		weapon_finish_late_reloads(weapon_index);
}

/* Plays the animation of a weapon on the unit that holds it: 2 and 3 a shot of the first or second barrel, 4
   and 5 chambering for the first or second magazine, 6 and 7 a charge by the first or second trigger, 54 to
   56 overheating, overheated and recovering. 12 to 17 and 57 to 59 are the same for the second hand. */
// @retail 0xe7440
bool __stdcall unit_action_play_weapon_animation(long unit_index, s_unit_request *request)
{
	real blend = 0.06675f;
	long mode;
	long name;

	switch (request->type)
	{
	case 2:
	case 3:
	case 12:
	case 13:
		blend = 0.0f;
	case 4:
	case 5:
	case 6:
	case 7:
	case 54:
	case 55:
	case 56:
		mode = 0;
		break;
	case 14:
	case 15:
	case 16:
	case 17:
	case 57:
	case 58:
	case 59:
		mode = 3;
		break;
	default:
		__assume(0);
	}

	switch (request->type)
	{
	case 2:
		name = 0x6000006;
		break;
	case 3:
		name = 0x6000007;
		break;
	case 4:
		name = 0x9000004;
		break;
	case 5:
		name = 0x9000005;
		break;
	case 6:
		name = 0x9000008;
		break;
	case 7:
		name = 0x9000009;
		break;
	case 12:
		name = 0xb00053e;
		break;
	case 13:
		name = 0xb00053f;
		break;
	case 14:
		name = 0xe00053c;
		break;
	case 15:
		name = 0xe00053d;
		break;
	case 16:
		name = 0xe000540;
		break;
	case 17:
		name = 0xe000541;
		break;
	case 54:
		name = 0xb00006d;
		break;
	case 55:
		name = 0xa000066;
		break;
	case 56:
		name = 0x8000071;
		break;
	case 57:
		name = 0x1000067e;
		break;
	case 58:
		name = 0xf00067f;
		break;
	case 59:
		name = 0xd000680;
		break;
	default:
		__assume(0);
	}
	return unit_animation_play_name(unit_index, name, blend, NULL, mode);
}

/* what an object is created from (object_placement_set_defaults, object_new_from_placement) */
struct s_unit_action_object_placement
{
	byte unknown00[0x18];
	dword flags;
	point3f position;
	vector3f forward;
	vector3f up;
	byte unknown40[0xc4 - 0x40];
};

/* a grenade type of the game globals (0x2c bytes) */
struct s_unit_action_grenade
{
	byte unknown00[0x28];
	long projectile_tag_index;
};

void simulation_object_mark_changed(long object_index, dword mask);
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *data);
void __stdcall object_link_to_parent_node(long parent_index, long object_index, short node_index);
vector3f *vector3f_get_any_perpendicular(vector3f const *v, vector3f *out);
real vector3f_normalize_get_length(vector3f *v);

/* Creates a grenade in the unit's hand. Units with actors and cancelled throws spend no grenades. If
   creation fails, the animated throw waits for its animation to end. */
// @retail 0xe7730
void __stdcall unit_action_create_held_grenade(long unit_index)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);

	if (unit->current_grenade_index != NONE)
	{
		byte *globals = (byte *)g_globals_tag;
		s_unit_action_grenade *grenade = *(long *)(globals + 0x100) ?
			&(*(s_unit_action_grenade **)(globals + 0x104))[unit->current_grenade_index] : NULL;
		bool has_grenade = true;

		if (unit->actor_index == NONE && !actions->grenade_cancelled)
		{
			if (unit->grenade_counts[unit->current_grenade_index] > 0)
			{
				unit->grenade_counts[unit->current_grenade_index]--;
				simulation_object_mark_changed(unit_index, 0x400000);
			}
			else
			{
				has_grenade = false;
			}
		}

		if (grenade && has_grenade)
		{
			s_object_marker marker;
			s_effect_owner owner;
			s_unit_action_object_placement data;

			object_find_markers(unit_index, 0x9000100, &marker, 1, false);
			owner.player_index = unit->player_index;
			owner.object_index = unit_index;
			owner.team = unit->team;
			object_placement_set_defaults(&data, grenade->projectile_tag_index, unit_index, &owner);
			data.flags |= 4;
			data.forward = UNIT_ACTION_UNIT_GET(unit_index)->aim_direction;
			vector3f_normalize_get_length(vector3f_get_any_perpendicular(&data.forward, &data.up));
			data.position = marker.matrix.position;

			long projectile_index = object_new_from_placement(&data);

			if (projectile_index != NONE)
			{
				object_link_to_parent_node(unit_index, projectile_index, (short)(marker.node_index));
				actions->grenade_projectile_index = projectile_index;
				actions->grenade_type = unit->current_grenade_index;
				actions->grenade_state = 2;
				return;
			}
		}
	}
	actions->grenade_state = 3;
}

/* where a player's grenade starts, measured from the eyes (part of the block at +0x134 of the globals) */
struct s_unit_action_grenade_throw
{
	byte unknown00[0x60];
	real forward_offset;
	real left_offset;
	real up_offset;
};

void object_detach_from_parent(long object_index);
bool simulation_unit_is_local_on_client(long unit_index, long flag);
void unit_get_eye_position(long unit_index, point3f *position);
void simulation_event_request_grenade_release(long unit_index, short grenade_type, point3f const *origin, vector3f const *forward);
void __stdcall object_request_deletion(long object_index);
void unit_camouflage_weaken(long unit_index, real amount, real limit);
point3f *object_get_world_position(long object_index, point3f *result);
long actor_get_grenade_launch_velocity(long actor_index, point3f const *target, vector3f *velocity);
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	struct s_location const *location, bool unknown);
bool object_get_platform_velocity(long object_index, vector3f *velocity, bool definition_flag_required);
void projectile_apply_impulse(long projectile_index, vector3f const *impulse);
bool __stdcall object_move_out_of_wall(long object_index, point3f const *point, long ignore_unit_index);
void __stdcall simulation_object_create_entities(long object_index);
void projectile_attach_at_impact(long projectile_index, long object_index, short node_index, point3f const *point,
	vector3f const *forward);
extern vector3f *g_real_math_up3d;

/* the definition of the seat a unit sits in (0xb0 bytes); it must sit in one */
PRIVATE __forceinline byte *unit_action_seat_get(s_unit_action_unit *unit)
{
	byte *parent_definition = g_tag_instances[UNIT_ACTION_UNIT_GET(unit->parent_object_index)->definition_index & 0xffff].bytes;

	return *(byte **)(parent_definition + 0x1cc) + unit->seat_index * 0xb0;
}

/* Releases the grenade or attaches it to a boarding seat's marker (seat flag 11). A local unit on a client
   requests release from the host even for a cancelled throw, then deletes its copy. Elsewhere a cancelled
   throw just discards the grenade. */
// @retail 0xe7900
void __stdcall unit_action_release_grenade(long unit_index, bool spread, point3f const *origin_override,
	vector3f const *direction_override)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	s_unit_definition *unit_tag = (s_unit_definition *)g_tag_instances[unit->definition_index & 0xffff].bytes;
	long projectile_index = actions->grenade_projectile_index;

	if (projectile_index == NONE)
	{
		actions->grenade_state = 3;
		return;
	}

	short grenade_type = actions->grenade_type;
	s_unit_action_unit *projectile = UNIT_ACTION_UNIT_GET(projectile_index);
	long marker_name = NONE;
	bool attach = false;
	bool flag17;
	vector3f velocity;

	actions->grenade_projectile_index = NONE;
	actions->grenade_type = NONE;
	flag17 = TEST_FIELD_BIT((projectile->object_flags >> 17) & 1);
	bit_vector_set(&projectile->object_flags, 17, false);
	projectile->havok_state_flags &= ~2;
	object_detach_from_parent(projectile_index);
	bit_vector_set(&projectile->object_flags, 17, flag17);

	if (unit->parent_object_index != NONE && unit->seat_index != NONE)
	{
		byte *seat = unit_action_seat_get(unit);

		if (TEST_FIELD_BIT((*(dword *)seat >> 11) & 1))
		{
			attach = true;
			marker_name = *(long *)(seat + 0x10);
		}
	}

	if (simulation_unit_is_local_on_client(unit_index, 1))
	{
		point3f origin;
		vector3f forward;

		unit_get_eye_position(unit_index, &origin);
		forward = unit->aim_direction;
		simulation_event_request_grenade_release(unit_index, grenade_type, &origin, &forward);
	}
	else if (!actions->grenade_cancelled)
	{
		point3f origin;
		bool placed = true;

		if (!attach)
		{
			if (unit->actor_index != NONE)
			{
				point3f center;

				object_get_world_position(projectile_index, &center);
				actor_get_grenade_launch_velocity(unit->actor_index, &center, &velocity);
			}
			else
			{
				vector3f direction;

				if (origin_override && direction_override)
				{
					origin = *origin_override;
					direction = *direction_override;
				}
				else
				{
					unit_get_eye_position(unit_index, &origin);
					direction = unit->aim_direction;
				}

				if (unit->player_index != NONE)
				{
					s_unit_action_grenade_throw *throw_globals = *(s_unit_action_grenade_throw **)((byte *)g_globals_tag + 0x134);
					vector3f const *up = g_real_math_up3d;
					vector3f forward = direction;
					vector3f left;
					vector3f normal;
					point3f position;

					cross3f(up, &forward, &left);
					if (vector3f_normalize_get_length(&left) == 0.0f)
						left = *up;
					cross3f(&forward, &left, &normal);
					vector3f_normalize_get_length(&normal);
					vector3f_add_scaled((vector3f const *)&origin, &forward, throw_globals->forward_offset, (vector3f *)&position);
					vector3f_add_scaled((vector3f const *)&position, &left, throw_globals->left_offset, (vector3f *)&position);
					vector3f_add_scaled((vector3f const *)&position, &normal, throw_globals->up_offset, (vector3f *)&position);
					object_set_position_and_axes(projectile_index, &position, NULL, NULL, NULL, false);
					spread = false;
				}

				(void)direction.i; /* does nothing; written this way to match the original's code */
				vector3f_scale(&direction, unit_tag->unit.grenade_velocity, &velocity);
			}

			/* An early interruption blends the throw with a speed of 0.6 to 1.4 along the aim.
			   The closer the throw is to release, the more of its intended velocity it keeps. */
			if (spread && actions->grenade_throw_maximum > 0)
			{
				real ratio = (real)actions->grenade_throw_count / (real)actions->grenade_throw_maximum;

				if (1.0f > ratio)
				{
					vector3f aim;
					vector3f scaled_velocity;

					vector3f_scale(&unit->aim_direction, random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, 0.6f, 1.4f), &aim);
					vector3f_scale(&velocity, ratio, &scaled_velocity);
					real aim_weight = 1.0f - ratio;

					velocity.i = aim.i * aim_weight + scaled_velocity.i;
					velocity.j = aim.j * aim_weight + scaled_velocity.j;
					velocity.k = aim.k * aim_weight + scaled_velocity.k;
				}
			}

			vector3f parent_velocity;

			if (object_get_platform_velocity(unit_index, &parent_velocity, true))
				vector3f_add(&velocity, &parent_velocity, &velocity);
			velocity.i -= projectile->linear_velocity.i;
			velocity.j -= projectile->linear_velocity.j;
			velocity.k -= projectile->linear_velocity.k;
			projectile_apply_impulse(projectile_index, &velocity);
			/* the block is there to match the original's code */
			{
				point3f release_point;

				unit_get_eye_position(unit_index, &release_point);
				placed = object_move_out_of_wall(projectile_index, &release_point, unit_index);
			}
		}

		if (placed)
		{
			simulation_object_create_entities(projectile_index);
			if (attach)
			{
				s_object_marker marker;

				object_find_markers(unit->parent_object_index, marker_name, &marker, 1, false);
				bit_vector_set((dword *)((byte *)UNIT_ACTION_UNIT_GET(projectile_index) + 0x12c), 10, true);
				projectile_attach_at_impact(projectile_index, unit->parent_object_index, marker.node_index, &marker.matrix.position, NULL);
			}
			unit_camouflage_weaken(unit_index, 0, 0);
			actions->grenade_state = 3;
			return;
		}
	}
	object_request_deletion(projectile_index);
	unit_camouflage_weaken(unit_index, 0, 0);
	actions->grenade_state = 3;
}

/* A grenade request (type 22) can cancel release after showing the throw. An immediate request skips the
   animation, ignores cancel and supplies the origin and direction for a player's throw. */
struct s_unit_request_throw_grenade
{
	long type;
	bool cancel;
	bool immediate;
	byte unknown06[2];
	point3f origin;
	vector3f direction;
};

bool weapon_blocks_grenades(long weapon_index);
short unit_grenades_left_of_type(long unit_index, short grenade_type);
bool unit_weapon_is_awaiting_recovery(long unit_index, long equipped_slot_index);
long unit_get_player_index(long unit_index);
void new_hud_flash_warning_icon(long user_index, long icon_index, long flash_count, long cancelled_icon);
long game_time_seconds_to_ticks(real seconds);
void unit_action_face_aim(long unit_index);
void unit_set_first_person_state(long unit_index, long type);
long effect_start_at_object_position(long object_index, s_effect_owner const *owner, real scale_a, long tag_index, real scale_b,
	point3f const *origin, vector3f const *direction);
bool object_definition_request_without_bitmaps(long tag_index);
void __stdcall simulation_event_send_grenade_start(long unit_index);

/* the definition of the grenade type that a unit has selected */
PRIVATE inline s_unit_action_grenade *unit_action_grenade_get(s_unit_action_unit *unit)
{
	byte *globals = (byte *)g_globals_tag;

	return *(long *)(globals + 0x100) ?
		&(*(s_unit_action_grenade **)(globals + 0x104))[unit->current_grenade_index] : NULL;
}

/* Only bipeds with grenades can throw. A weapon can block the throw. Boarding seats need a valid marker.
   Immediate throws bypass animation, ride (state flag 25) and active throw checks and return false even on
   release. Both paths request a drop of the second weapon. */
// @retail 0xe7fb0
bool __stdcall unit_grenade_begin_throw(long unit_index, s_unit_request *request)
{
	bool result;
	{
		s_record_pool *objects = g_object_headers;
		s_unit_request_throw_grenade *throw_request = (s_unit_request_throw_grenade *)request;
		s_unit_action_unit *unit = ((s_unit_action_header *)objects->data)[unit_index & 0xffff].unit;
		s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
		s_unit_action_grenade *grenade = NULL;
		long weapon_index = unit_action_hand_weapon_get(unit, 0);
		result = false;

		if (unit->current_grenade_index != NONE)
			grenade = unit_action_grenade_get(unit);

		if (unit->object_type != 0 || weapon_blocks_grenades(weapon_index))
			goto done;
		if ((unit_animation_blocks_new_action(unit_index) || (TEST_FIELD_BIT((UNIT_ACTION_UNIT_GET(unit_index)->state_flags >> 25) & 1))) &&
			!throw_request->immediate)
		{
			goto done;
		}

		bool animate = true;

		if (unit->parent_object_index != NONE && unit->seat_index != NONE)
		{
			byte *seat = unit_action_seat_get(unit);
			dword seat_flags = *(dword *)seat;

			if (!(TEST_FIELD_BIT((seat_flags >> 5) & 1)))
				animate = false;
			if (TEST_FIELD_BIT((seat_flags >> 11) & 1))
			{
				long marker_name = *(long *)(seat + 0x10);
				s_object_marker marker;

				if (!marker_name || object_find_markers(unit->parent_object_index, marker_name, &marker, 1, false) != 1)
					goto done;
			}
		}

		if (!grenade || unit_grenades_left_of_type(unit_index, UNIT_ACTION_UNIT_GET(unit_index)->current_grenade_index) <= 0)
		{
			/* no grenade to throw: icon 0 flashes for the unit's player */
			if (animate && unit_get_player_index(unit_index) != NONE)
			{
				long player_value = *(short *)(g_player_records->data + (unit_get_player_index(unit_index) & 0xffff) * 0x21c + 0x28);

				if (player_value != NONE)
					new_hud_flash_warning_icon(player_value, 0, 1, NONE);
			}
		}
		else
		{
			if (!throw_request->immediate && TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(actions, 0x16)))
				goto done;

			c_animation_channel *channel = NULL;

			/* from here on animate tells that the weapon is overheated, which has its own throw animation */
			animate = unit_weapon_is_awaiting_recovery(unit_index, 0);
			unit_action_interrupt(unit_index, 0x16);
			unit_action_interrupt(unit_index, 8);
			unit_action_interrupt(unit_index, 0x12);
			unit_action_interrupt(unit_index, 0);
			unit_action_interrupt(unit_index, 0xa);
			unit_action_interrupt(unit_index, 0x1b);
			unit_request_by_type(unit_index, 0x13);

			if (throw_request->immediate)
			{
				actions->grenade_state = 1;
				actions->grenade_throw_count = 0;
				actions->grenade_cancelled = false;
				unit_action_create_held_grenade(unit_index);
				unit_action_release_grenade(unit_index, false, &throw_request->origin, &throw_request->direction);
				goto done;
			}

			if (!(animate && unit_animation_play_name(unit_index, 0x1000006c, 0.1335f, &channel, 0)) &&
				!unit_animation_play_name(unit_index, 0xd000021, 0.1335f, &channel, 0))
			{
				goto done;
			}

			actions->grenade_state = 1;
			actions->grenade_throw_count = 0;
			actions->grenade_throw_maximum = 0;
			actions->grenade_cancelled = throw_request->cancel;

			real event_time = channel->get_event_time();

			if (event_time >= 0.0f)
				actions->grenade_throw_maximum = (char)game_time_seconds_to_ticks(event_time);
			if (unit->parent_object_index == NONE)
			{
				unit_action_face_aim(unit_index);
				unit_set_first_person_state(unit_index, 0x1a + (animate != false));
				unit_zoom_cancel(unit_index, 0);
			}
			if (*(long *)((byte *)grenade + 8) != NONE)
				effect_start_at_object_position(unit_index, NULL, 0.0f, *(long *)((byte *)grenade + 8), 0.0f, NULL, NULL);
			if (*(long *)((byte *)grenade + 0x20) != NONE)
				object_definition_request_without_bitmaps(*(long *)((byte *)grenade + 0x20));
			simulation_event_send_grenade_start(unit_index);
			result = true;
		}
		if (result)
			actions->active[0] |= 0x400000;
	}
done:
	return result;
}

bool unit_animation_is_playing_name(long unit_index, long name);
bool __stdcall weapon_begin_stow(long weapon_index, bool immediate);
void __stdcall weapon_clear_triggers_and_magazines(long weapon_index);
void item_put_in_inventory(long weapon_index);

/* Creates the grenade on tick two and releases it on the first later tick at or past the animation event,
   or on tick three if there is no event. The action waits for the throw animation to end. */
// @retail 0xe8380
bool __stdcall unit_action_throw_grenade_update(long unit_index, long type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	bool result = true;
	char count = ++actions->grenade_throw_count;

	switch ((char)actions->grenade_state)
	{
	case 1:
		if (count >= 2)
			unit_action_create_held_grenade(unit_index);
		break;
	case 2:
		if (count >= actions->grenade_throw_maximum)
			unit_action_release_grenade(unit_index, false, NULL, NULL);
		break;
	case 3:
		if (!unit_animation_is_playing_name(unit_index, 0xd000021) && !unit_animation_is_playing_name(unit_index, 0x1000006c))
		{
			actions->grenade_state = 0;
			result = false;
		}
		break;
	}
	return result;
}

/* Releases a grenade that is already in the hand when the throw is broken off. */
// @retail 0xe8420
void __stdcall unit_action_throw_grenade_interrupted(long unit_index, long type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));

	unit_action_release_grenade(unit_index, true, NULL, NULL);
	actions->grenade_state = 0;
}

/* Takes the weapon out of a unit's hand and into its inventory at once. */
// @retail 0xe8460
void unit_action_stow_weapon(long unit_index, bool primary)
{
	s_record_pool *objects = g_object_headers;
	long hand = !primary;
	long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), hand);

	if (weapon_index != NONE)
	{
		s_unit_action_unit *current = ((s_unit_action_header *)objects->data)[unit_index & 0xffff].unit;

		weapon_finish_late_reloads(weapon_index);
		weapon_begin_stow(weapon_index, true);
		*(short *)((byte *)UNIT_ACTION_UNIT_GET(weapon_index) + 0x16e) = 0;
		weapon_clear_triggers_and_magazines(weapon_index);
		item_put_in_inventory(weapon_index);
		(&current->current_weapon_index)[hand] = NONE;
		unit_set_first_person_state(unit_index, primary ? 0x18 : 0x19);
	}
}

/* Returns false while waiting for the holster animation. Otherwise the weapon goes into inventory even if
   it cannot start that animation. Silent mode skips the first person holster request, and with immediate
   set as well it skips the unit's holster animation too. */
// @retail 0xe8510
bool unit_action_holster_weapon(long unit_index, bool immediate, bool silent, bool primary)
{
	long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), !primary);
	bool result = true;

	if (weapon_index != NONE)
	{
		long name = primary ? 0x8000025 : 0xd000539;

		if (unit_animation_is_playing_name(unit_index, name) && !immediate)
		{
			result = false;
		}
		else if (silent && immediate)
		{
			result = true;
		}
		else if (weapon_begin_stow(weapon_index, immediate))
		{
			unit_zoom_cancel(unit_index, 0);
			if (!silent)
				unit_set_first_person_state(unit_index, primary ? 0x12 : 0x13);
			result = unit_animation_play_name(unit_index, name, 0.267f, NULL, primary ? 0 : 3) ? immediate : true;
		}
		if (result)
			unit_action_stow_weapon(unit_index, primary);
	}
	return result;
}

bool unit_animation_set_weapon(long unit_index, long action_name, long state_name, bool flag);
byte unit_animation_supports_weapon(long unit_index, long unknown, long state_name, long action_name);
void __stdcall unit_attach_weapon_to_hand(long weapon_index, long unit_index, long secondary);
void __stdcall weapon_begin_draw(long weapon_index, bool silent, bool immediate);

/* Gives a unit the animations for an empty hand (0x7000001) or, in a seat that controls the vehicle's weapon
   but does not steer, those for that weapon. */
// @retail 0xe8620
void __stdcall unit_action_reset_weapon_animations(long unit_index, bool flag)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	long state_name = 0x7000001;
	long action_name = 0x7000001;

	if (unit->parent_object_index != NONE && unit->seat_index != NONE)
	{
		s_unit_seat_definition *seat = (s_unit_seat_definition *)unit_action_seat_get(unit);
		long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit->parent_object_index), 0);

		if (TEST_FIELD_BIT(seat->flags.controls_weapon) && !TEST_FIELD_BIT(seat->flags.can_steer) && weapon_index != NONE)
		{
			byte *s_equipped_weapon_tag = g_tag_instances[UNIT_ACTION_UNIT_GET(weapon_index)->definition_index & 0xffff].bytes;

			state_name = *(long *)(s_equipped_weapon_tag + 0x288);
			action_name = *(long *)(s_equipped_weapon_tag + 0x28c);
		}
	}
	unit_animation_set_weapon(unit_index, action_name, state_name, flag);
}

/* Takes the weapon of the desired slot into a hand, with its animations and its draw animation. unknown is
   the animation mode (0x7000101 the present one). A unit on foot that has no animations for the weapon in
   that mode keeps its hand empty. 0x400054b is the weapon class for a weapon in each hand. */
// @retail 0xe8720
void __stdcall unit_action_draw_weapon(long unit_index, long unknown, bool immediate, bool silent, bool primary)
{
	s_record_pool *objects = g_object_headers;
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	long hand = !primary;
	long primary_index = primary != false;
	short other_slot = ((s_unit_action_header *)objects->data)[unit_index & 0xffff].unit->weapon_slots[primary_index];
	long other_weapon_index = NONE;
	if (other_slot != NONE)
		other_weapon_index = ((s_unit_action_header *)objects->data)[unit_index & 0xffff].unit->weapon_object_indices[other_slot];
	long has_other;
	bool is_vehicle;

	has_other = other_weapon_index != NONE;
	is_vehicle = ((dword)(1 << unit->object_type) >> 1) & 1;

	long slot = unit->weapon_slots[hand];

	if (slot != NONE)
	{
		long i;

		for (i = 0; i < 2; i++)
		{
			if (unit->current_weapon_indices[i] == slot)
			{
				unit_action_reset_weapon_animations(unit_index, primary);
				return;
			}
		}
		long weapon_index = unit->weapon_object_indices[slot];

		if (weapon_index != NONE)
		{
			byte *s_equipped_weapon_tag = g_tag_instances[UNIT_ACTION_UNIT_GET(weapon_index)->definition_index & 0xffff].bytes;
			long state_name = *(long *)(s_equipped_weapon_tag + 0x288);

			if (has_other)
				state_name = 0x400054b;
			if (unit_animation_supports_weapon(unit_index, unknown, state_name, *(long *)(s_equipped_weapon_tag + 0x28c)) || is_vehicle)
			{
				unit_animation_set_weapon(unit_index, *(long *)(s_equipped_weapon_tag + 0x28c), state_name, primary);
			}
			else if (unit->seat_index == NONE)
			{
				unit_action_reset_weapon_animations(unit_index, primary);
				return;
			}

			unit_attach_weapon_to_hand(weapon_index, unit_index, hand);
			unit->current_weapon_indices[hand] = (char)slot;
			unit->weapon_ready_times[slot] = g_game_time_globals->game_time;

			bool animate = unit_weapon_is_awaiting_recovery(unit_index, primary != false);

			weapon_begin_draw(weapon_index, silent, immediate);
			if (!silent)
			{
				long type = 0x14;
				if (primary)
				{
					if (animate)
						type = 0x16;
				}
				else
				{
					type = 0x15;
					if (animate)
						type = 0x16;
				}
				unit_set_first_person_state(unit_index, type);
			}
			unit_zoom_cancel(unit_index, 0);
			if (immediate || has_other && primary)
				return;
			if (animate &&
				unit_animation_play_name(unit_index, primary ? 0x1000006e : 0x15000538, 0.267f, NULL, primary ? 0 : 3))
			{
				return;
			}
			unit_animation_play_name(unit_index, primary ? 0x5000024 : 0xa000537, 0.267f, NULL, primary ? 0 : 3);
			return;
		}
	}
	unit_action_reset_weapon_animations(unit_index, primary);
}

/* the request to switch weapons (types 8 and 18) */
struct s_unit_request_weapon_switch
{
	long type;
	bool immediate;
	bool silent;
	byte unknown06[0x20 - 0x6];
};

bool __stdcall unit_can_ready_weapon(long unit_index, long unknown, long weapon_index);
bool unit_animation_stop_name(long unit_index, long name);
void weapon_notify_player_view(long weapon_index, long unknown);
bool weapon_return_from_stowed_state(long weapon_index);

/* Switches the weapon in the first hand (type 8) or the second (type 18) to that of the desired slot. The
   action stays active while the old weapon is being put away. */
// @retail 0xe8980
bool __stdcall unit_action_weapon_switch(long unit_index, s_unit_request *request)
{
	s_unit_request_weapon_switch *switch_request = (s_unit_request_weapon_switch *)request;
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	bool primary = request->type == 8;
	long hand = !primary;
	bool result = false;

	if (switch_request->immediate ||
		unit->weapon_slots[hand] != (&unit->current_weapon_index)[hand] && !unit_animation_blocks_new_action(unit_index) &&
		!TEST_FIELD_BIT((UNIT_ACTION_UNIT_GET(unit_index)->state_flags >> 25) & 1) && !unit_action_active(unit_index, 0x16))
	{
		long weapon_index = unit_inventory_weapon_index(unit_index, UNIT_ACTION_UNIT_GET(unit_index)->weapon_slots[hand]);

		if (unit->weapon_slots[hand] == NONE || weapon_index != NONE && unit_can_ready_weapon(unit_index, NONE, weapon_index))
		{
			unit_action_interrupt(unit_index, 0);
			unit_action_interrupt(unit_index, 0xa);
			unit_action_interrupt(unit_index, 0x1b);
			unit_action_interrupt(unit_index, 0x16);
			if (unit_action_holster_weapon(unit_index, switch_request->immediate, switch_request->silent, primary))
			{
				unit_action_draw_weapon(unit_index, 0x7000101, switch_request->silent, switch_request->silent, primary);
			}
			else
			{
				long type = primary ? 8 : 0x12;

				actions->active[type >> 5] |= 1 << (type & 0x1f);
			}
			result = true;
		}
	}
	return result;
}

/* Waits until the old weapon is put away, then draws the new one. If the weapon in the hand has become the
   desired one again, it is taken up again. */
// @retail 0xe8b20
bool __stdcall unit_action_advance_weapon_change(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	bool primary = type == 8;
	long hand = !primary;
	bool result = true;

	if (unit->weapon_slots[hand] == (&unit->current_weapon_index)[hand])
	{
		if (unit_animation_stop_name(unit_index, primary ? 0x8000025 : 0xd000539))
		{
			long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), hand);

			if (weapon_index != NONE)
			{
				weapon_notify_player_view(weapon_index, 0);
				weapon_return_from_stowed_state(weapon_index);
			}
		}
		result = false;
	}
	else if (!unit_animation_blocks_new_action(unit_index) && unit_action_holster_weapon(unit_index, false, false, primary))
	{
		unit_action_draw_weapon(unit_index, 0x7000101, false, false, primary);
		result = false;
	}
	return result;
}

/* Completes a weapon switch at once if one is running. The reference to the pool is there to match the
   original's code. */
// @retail 0xe8c10
void __stdcall unit_action_weapon_switch_interrupted(long unit_index, long type)
{
	s_record_pool *objects = g_object_headers;
	s_record_pool *&pool = objects;
	s_unit_action_unit *unit = ((s_unit_action_header *)pool->data)[unit_index & 0xffff].unit;
	bool primary = type == 8;

	if (bit_vector_test(UNIT_ACTIONS_GET(unit)->active, type))
	{
		unit_action_holster_weapon(unit_index, true, false, primary);
		unit_action_draw_weapon(unit_index, 0x7000101, false, false, primary);
	}
}

/* Draws the new weapon when the animation that puts the old one away has ended. */
// @retail 0xe8d10
void __stdcall unit_action_weapon_switch_finished(long unit_index, long type)
{
	bool primary = type == 8;

	unit_action_holster_weapon(unit_index, true, false, primary);
	unit_action_draw_weapon(unit_index, 0x7000101, false, false, primary);
}

struct s_object;
bool unit_is_dual_wielding(long unit_index);
void weapon_merge_ammunition(long weapon_index, long other_index);
void unit_remove_weapon_from_slot(long unit_index, long slot_index, long mode, bool flag);
s_object *object_try_get(long object_index, dword type_mask);
void __stdcall hud_message_expire_item_count(long value, long definition_index);

/* the local user a player belongs to, NONE for a player of another machine */
PRIVATE inline short unit_action_player_value28_get(long player_index)
{
	return *(short *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x28);
}

/* Drops the weapon in the first hand (type 9) or the second (type 19) and draws the one of the desired slot.
   If the weapon in the other hand is of the same kind, it gets the rounds. The copies of the object pool are
   there to match the original's code. */
// @retail 0xe8de0
bool __stdcall unit_action_drop_weapon(long unit_index, s_unit_request *request)
{
	s_record_pool *objects = g_object_headers;
	s_record_pool *weapon_objects = g_object_headers;
	s_record_pool *other_objects = g_object_headers;
	bool primary = request->type == 9;
	long hand = !primary;
	long slot = (&((s_unit_action_header *)objects->data)[unit_index & 0xffff].unit->current_weapon_index)[hand];
	long weapon_index = unit_action_pool_hand_weapon_get(weapon_objects, unit_index, hand);
	long mode;
	bool flag;
	bool result = false;

	if (weapon_index != NONE)
	{
		if (!primary)
		{
			mode = 3;
			flag = primary;
		}
		else if (unit_is_dual_wielding(unit_index))
		{
			mode = 2;
			flag = !*((bool *)request + 4);
		}
		else
		{
			mode = 0;
			flag = !*((bool *)request + 4);
		}

		long other_index = unit_action_pool_hand_weapon_get(other_objects, unit_index, primary != false);

		if (other_index != NONE &&
			UNIT_ACTION_UNIT_GET(weapon_index)->definition_index == UNIT_ACTION_UNIT_GET(other_index)->definition_index)
		{
			weapon_merge_ammunition(other_index, weapon_index);
		}
		unit_action_interrupt(unit_index, 8);
		unit_action_interrupt(unit_index, 0x12);
		unit_action_interrupt(unit_index, 0);
		unit_action_interrupt(unit_index, 0xa);
		unit_action_interrupt(unit_index, 0x1b);
		unit_action_interrupt(unit_index, 0x16);
		unit_action_stow_weapon(unit_index, primary);
		unit_remove_weapon_from_slot(unit_index, slot, mode, flag);
		unit_action_draw_weapon(unit_index, 0x7000101, false, false, primary);

		if (unit_get_player_index(unit_index) != NONE)
		{
			long value = unit_action_player_value28_get(unit_get_player_index(unit_index));

			if (value != NONE)
				hud_message_expire_item_count(value, UNIT_ACTION_UNIT_GET(weapon_index)->definition_index);
		}
		result = true;
	}
	return result;
}

/* the request to pick up a weapon (type 20); mode is that of unit_give_weapon */
struct s_unit_request_pickup_weapon
{
	long type;
	long weapon_index;
	short mode;
	byte unknown0a[0x20 - 0xa];
};

bool __stdcall unit_get_weapon_pickup_options(long unit_index, long weapon_index, bool *modes);
bool __stdcall unit_give_weapon(long unit_index, long weapon_index, short mode);
void __stdcall hud_message_show_item_pickup(long definition_index, long value);
void __stdcall ai_on_weapon_trade(long actor_index, long weapon_index, long player_index, long other_weapon_index);

/* Picks up a weapon that nobody holds (type 20), if unit_get_weapon_pickup_options allows the way that the
   mode asks for. */
// @retail 0xe9000
bool __stdcall unit_action_pickup_weapon(long unit_index, s_unit_request *request)
{
	s_unit_request_pickup_weapon *pickup = (s_unit_request_pickup_weapon *)request;
	s_unit_action_unit *weapon = UNIT_ACTION_UNIT_GET(pickup->weapon_index);
	bool result = false;
	bool modes[4];

	if (*(long *)((byte *)weapon + 0x154) == NONE && unit_get_weapon_pickup_options(unit_index, pickup->weapon_index, modes))
	{
		bool allowed;

		switch (pickup->mode)
		{
		case 0:
		case 1:
			allowed = modes[0] && unit_inventory_weapon_index(unit_index, UNIT_ACTION_UNIT_GET(unit_index)->current_weapon_index) == NONE;
			break;
		case 3:
			allowed = modes[0];
			break;
		case 4:
			allowed = modes[2];
			break;
		case 5:
			allowed = modes[1];
			break;
		case 6:
			allowed = modes[3];
			break;
		default:
			goto done;
		}
		if (allowed)
		{
			unit_action_interrupt(unit_index, 8);
			unit_action_interrupt(unit_index, 0x12);
			unit_action_interrupt(unit_index, 0);
			unit_action_interrupt(unit_index, 0xa);
			unit_action_interrupt(unit_index, 0x1b);
			unit_action_interrupt(unit_index, 0x16);
			if (unit_give_weapon(unit_index, pickup->weapon_index, pickup->mode))
			{
				hud_message_show_item_pickup(weapon->definition_index,
					unit_get_player_index(unit_index) == NONE ? NONE : unit_action_player_value28_get(unit_get_player_index(unit_index)));
				unit_zoom_cancel(unit_index, 0);
				result = true;
			}
		}
	}
done:
	return result;
}

/* Gives the weapon of a unit without a player to a player's unit and takes that one's weapon for it (type 21;
   the player is at +4 of the request). If the player cannot take the weapon, the unit gets it back. The two
   copies of the object pool are there to match the original's code. */
// @retail 0xe9190
bool __stdcall unit_action_trade_weapons(long unit_index, s_unit_request *request)
{
	s_record_pool *objects = g_object_headers;
	s_record_pool *other_objects = g_object_headers;
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	long player_index = *(long *)((byte *)request + 4);
	bool given = false;

	if (unit->player_index == NONE)
	{
		long player_unit_index = *(long *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x2c);
		long weapon_index = unit_action_pool_hand_weapon_get(objects, unit_index, 0);
		long other_weapon_index = unit_action_pool_hand_weapon_get(other_objects, player_unit_index, 0);

		if (weapon_index != NONE)
		{
			s_unit_request drop;

			drop.type = 9;
			*((bool *)&drop + 4) = true;
			unit_action_drop_weapon(unit_index, &drop);
			given = unit_give_weapon(player_unit_index, weapon_index, 4);
			if (given)
			{
				bool taken = false;

				if (other_weapon_index != NONE)
					taken = unit_give_weapon(unit_index, other_weapon_index, 3);
				if (unit->actor_index != NONE)
				{
					if (taken)
						ai_on_weapon_trade(unit->actor_index, weapon_index, *(long *)((byte *)request + 4), other_weapon_index);
					else
						ai_on_weapon_trade(unit->actor_index, weapon_index, *(long *)((byte *)request + 4), NONE);
				}
			}
			else
			{
				unit_give_weapon(unit_index, weapon_index, 3);
			}
		}
	}
	return given;
}

/* Plays an animation on a unit and on the units attached to it that belong to its model variant (object flag
   26). Returns whether any of them plays it. */
// @retail 0xe92e0
bool __stdcall unit_action_play_animation_tree(long object_index, long name)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(object_index);
	bool result = unit_animation_play_name(object_index, name, 0.0f, NULL, 0);

	for (long child_index = *(long *)((byte *)unit + 0x10); child_index != NONE; )
	{
		s_unit_action_header *header = UNIT_ACTION_HEADER_GET(child_index);
		s_unit_action_unit *child = header->unit;

		if ((TEST_FIELD_BIT((child->object_flags >> 26) & 1)) && ((1 << header->type) & 3) && unit_action_play_animation_tree(child_index, name))
			result = true;
		child_index = *(long *)((byte *)child + 0xc);
	}
	return result;
}

PRIVATE inline s_animation_state *unit_action_state_get(long unit_index)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	return (s_animation_state *)((byte *)unit + unit->animation_state_offset);
}

/* whether a channel has an animation */
PRIVATE inline bool unit_action_channel_valid(c_animation_channel const *channel)
{
	return channel->graph_tag_index != NONE && channel->animation_id.index != NONE;
}

/* Plays the animation down the tree of variant units. If request byte +4 is 1, matching animations finish
   on the unit and its direct children. Otherwise byte +5 pauses the unit's playing channels if 1, or
   resumes channel 2 if valid and channels 0 and 1 only if channel 2 is invalid. */
PRIVATE __forceinline bool unit_action_pause(long unit_index, s_unit_request *request, long name)
{
	bool result = false;

	if (unit_action_play_animation_tree(unit_index, name))
	{
		result = true;
		if (*((byte *)request + 4) == 1)
		{
			s_animation_state *state = unit_action_state_get(unit_index);

			if (state->current_set == name)
				state->channels_finish();
			for (long child_index = *(long *)((byte *)UNIT_ACTION_UNIT_GET(unit_index) + 0x10); child_index != NONE; )
			{
				s_animation_state *child_state = unit_action_state_get(child_index);

				if (child_state->current_set == name)
					child_state->channels_finish();
				child_index = *(long *)((byte *)UNIT_ACTION_UNIT_GET(child_index) + 0xc);
			}
		}
		else if (*((byte *)request + 5) == 1)
		{
			s_animation_state *state = unit_action_state_get(unit_index);

			if (unit_action_channel_valid(&state->channels[2]) && TEST_FIELD_BIT(state->channels[2].is_playing))
				state->channels[2].status_flags |= 1;
			if (unit_action_channel_valid(&state->channels[0]) && TEST_FIELD_BIT(state->channels[0].is_playing))
				state->channels[0].status_flags |= 1;
			if (unit_action_channel_valid(&state->channels[1]) && TEST_FIELD_BIT(state->channels[1].is_playing))
				state->channels[1].status_flags |= 1;
		}
		else
		{
			s_animation_state *state = unit_action_state_get(unit_index);

			if (unit_action_channel_valid(&state->channels[2]) && TEST_FIELD_BIT(state->channels[2].is_playing))
				state->channels[2].status_flags &= ~1;
			if (!unit_action_channel_valid(&state->channels[2]))
			{
				if (unit_action_channel_valid(&state->channels[0]) && TEST_FIELD_BIT(state->channels[0].is_playing))
					state->channels[0].status_flags &= ~1;
				if (unit_action_channel_valid(&state->channels[1]) && TEST_FIELD_BIT(state->channels[1].is_playing))
					state->channels[1].status_flags &= ~1;
			}
		}
	}
	return result;
}

/* Opens a vehicle (type 23, see vehicle_seat_request_opening) or a weapon that has just been deployed. */
// @retail 0xe9370
bool __stdcall unit_action_play_rise(long unit_index, s_unit_request *request)
{
	return unit_action_pause(unit_index, request, 0x700005c);
}

/* Closes a vehicle (type 24, see vehicle_seat_request_closing). */
// @retail 0xe9500
bool __stdcall unit_action_play_fall(long unit_index, s_unit_request *request)
{
	return unit_action_pause(unit_index, request, 0x700005d);
}

bool __stdcall unit_animation_base_change(long unit_index, long field_7c, long state_name, long weapon_name, long action_name,
	real blend, bool flags, long mode);
__declspec(noinline) void unit_action_set_horizontal_facing(long unit_index, point2f const *facing);
__declspec(noinline) void object_cancel_pose_blend(long unit_index);

/* the request to play a single animation (type 25); blend is 1 for 0.1 seconds, 2 for 0.2, else none */
struct s_unit_request_impulse
{
	long type;
	char blend;
	byte unknown05[3];
	long name;
	bool face;
	byte unknown0d[3];
	vector3f facing;
};

/* Plays a single animation (type 25) and may turn a unit that is attached to nothing to a given direction. A
   unit that has the animation only in mode 0x6000086 goes into that mode first. */
// @retail 0xe9690
bool __stdcall unit_action_play_impulse(long unit_index, s_unit_request *request)
{
	s_unit_request_impulse *impulse = (s_unit_request_impulse *)request;
	bool result = false;
	bool alternate = false;

	if (unit_action_animation_has_requested(unit_index, &alternate, impulse->name))
	{
		real blend = 0.0f;

		switch (impulse->blend)
		{
		case 1:
			blend = 0.1f;
			break;
		case 2:
			blend = 0.2f;
			break;
		}
		if (alternate)
			unit_animation_base_change(unit_index, 0x6000086, 0x7000101, 0x7000101, 0x400000c, blend, 0, 0);
		if (unit_animation_play_name(unit_index, impulse->name, blend, NULL, 0))
		{
			s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
			word *animation_flags = (word *)((byte *)unit + unit->animation_control_offset);

			*animation_flags |= 1;
			if (impulse->face && unit->parent_object_index == NONE)
				unit_action_set_horizontal_facing(unit_index, (point2f const *)&impulse->facing);
			result = true;
		}
	}
	return result;
}

__declspec(noinline) bool unit_action_play_facing_animation(long unit_index, long name, bool keep, vector3f const *facing, c_animation_channel **channel_out);

// Plays an animation without a blend. If it is a base animation and the unit is attached to nothing, the
// unit turns to facing or, without one, to its aim. keep lets the blend from an earlier pose go on.
// @retail 0xe9780
bool unit_action_play_facing_animation(long unit_index, long name, bool keep, vector3f const *facing, c_animation_channel **channel_out)
{
	bool result = false;
	c_animation_channel *channel = NULL;

	if (unit_animation_play_name(unit_index, name, 0.0f, &channel, 0))
	{
		s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

		if (!keep)
			object_cancel_pose_blend(unit_index);
		s_animation *animation = channel->animation_channel_get_clip();

		if (!animation->type && unit->parent_object_index == NONE)
		{
			if (facing)
				unit_action_set_horizontal_facing(unit_index, (point2f const *)facing);
			else
				unit_action_face_aim(unit_index);
		}
		result = true;
	}
	if (channel_out)
		*channel_out = channel;
	return result;
}

/* the request for a melee attack of an actor (type 26); melee_type 0 to 3 chooses the animation */
struct s_unit_request_melee
{
	long type;
	short melee_type;
	bool face;
	byte unknown07;
	vector3f facing;
	byte unknown14[0x20 - 0x14];
};

long unit_animation_get_name(long object_index);
bool biped_is_airborne(long object_index);

/* Starts an actor's melee attack (type 26). A prepared jump (0xd00003f) selects 0xa000040. Otherwise an
   airborne biped or a unit playing 0x800001e uses 0xe000038. Other attacks use the requested melee type.
   The blow falls in unit_action_on_animation_event. */
// @retail 0xe9830
bool __stdcall unit_action_melee(long unit_index, s_unit_request *request)
{
	s_unit_request_melee *melee = (s_unit_request_melee *)request;
	bool result = false;

	if (!unit_animation_blocks_new_action(unit_index))
	{
		s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

		if (!TEST_FIELD_BIT((unit->state_flags >> 25) & 1))
		{
			byte *definition = g_tag_instances[unit->definition_index & 0xffff].bytes;
			s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
			long state_name = unit_animation_get_name(unit_index);
			long name = NONE;
			bool airborne = false;

			if (unit->object_type == 0)
				airborne = biped_is_airborne(unit_index);
			if (state_name == 0xd00003f)
			{
				name = 0xa000040;
			}
			else if (airborne || state_name == 0x800001e)
			{
				name = 0xe000038;
			}
			else
			{
				switch (melee->melee_type)
				{
				case 0:
					name = 0x500000a;
					break;
				case 1:
					name = 0xa0005b9;
					break;
				case 2:
					name = 0xe00067d;
					break;
				case 3:
					name = 0xc0006cd;
					break;
				}
			}

			if (unit_action_play_facing_animation(unit_index, name, true, melee->face ? &melee->facing : NULL, NULL))
			{
				if (TEST_FIELD_BIT((*(dword *)(definition + 0xbc) >> 8) & 1))
					unit_animation_base_change(unit_index, 0x7000101, 0x7000101, 0x7000101, 0xc000043, 0.0f, 0, 2);
				actions->active[0] |= 0x4000000;
				result = true;
			}
		}
	}
	return result;
}

/* a melee animation for unit_action_choose_melee_animation; index is its first person state */
struct s_unit_action_melee_animation
{
	long name;
	long index;
	long first_person_name;
};

s_unit_action_melee_animation const g_unit_action_melee_animation_table[4] =
{
	{ 0xe000607, 0x21, 0xe000607 },
	{ 0xe000608, 0x22, 0xe000608 },
	{ 0xe000609, 0x23, 0xe000609 },
	{ 0xe00060a, 0x24, 0xe00060a },
};

s_animation const *first_person_weapon_animation_get(long weapon_index, long animation_name, long *frame_out);

/* Picks at random one of the melee animations that the weapon has in the first person, NULL if none. */
// @retail 0xe99a0
s_unit_action_melee_animation const *__stdcall unit_action_choose_melee_animation(long weapon_index)
{
	long indices[4];
	long count = 0;
	long i;

	for (i = 0; i < NUMBEROF(g_unit_action_melee_animation_table); i++)
	{
		if (first_person_weapon_animation_get(weapon_index, g_unit_action_melee_animation_table[i].first_person_name, NULL))
			indices[count++] = i;
	}
	if (count > 0)
		return &g_unit_action_melee_animation_table[indices[random_index(&g_random_seeds->deterministic_seed, count)]];
	return NULL;
}

void biped_set_melee_target(long unit_index, long target_index, bool flag);
s_object *object_try_get_bounded(long object_index, dword type_mask);

/* a number rounded to an integer in the processor's rounding mode, normally to the nearest */
__forceinline long unit_action_round_long(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

__forceinline char unit_action_round(real value)
{
	return (char)unit_action_round_long(value);
}

/* Starts or continues a melee attack. Mode 1 requests a normal strike, 2 a lunge and 0 a follow-up. Lunges
   (0xa0005bb on the ground, 0x130005bc in the air) do no damage themselves. They lead to a strike within
   two seconds. Strike timing uses 30 frames per second and prefers the first person clip. */
// @retail 0xe9a20
bool __stdcall unit_action_start_melee_strike(long unit_index, long mode, long target_index, byte flags)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long weapon_index = unit_action_hand_weapon_get(unit, 0);
	bool is_biped = (byte)(1 << unit->object_type) & 1;
	long name = NONE;
	long type;
	long first_person_name = NONE;
	bool result = false;

	long current = TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index)), 0x1b)) ? actions->melee_name : NONE;

	switch (current)
	{
	case 0xc000073:
		if (mode == 1)
		{
			name = 0xc000075;
			type = 0x1e;
			first_person_name = name;
		}
		else
		{
			name = 0x11000074;
			type = 0x1d;
		}
		break;
	case 0xa0005bb:
		name = 0xb0005b2;
		type = 0x26;
		first_person_name = name;
		break;
	case 0xc000075:
		if (mode == 1)
		{
			name = 0xc000077;
			type = 0x20;
			first_person_name = name;
		}
		else
		{
			name = 0x11000076;
			type = 0x1f;
		}
		break;
	case 0x130005bc:
		name = 0x140005b3;
		type = 0x28;
		first_person_name = name;
		break;
	case NONE:
	case 0xe000607:
	case 0xe000608:
	case 0xe000609:
	case 0xe00060a:
		if (mode == 2)
		{
			if (is_biped && biped_is_airborne(unit_index))
			{
				name = 0x130005bc;
				type = 0x27;
				first_person_name = name;
			}
			else
			{
				name = 0xa0005bb;
				type = 0x25;
				first_person_name = name;
			}
		}
		else if (mode == 1)
		{
			if (weapon_index != NONE)
			{
				s_unit_action_melee_animation const *animation = unit_action_choose_melee_animation(weapon_index);

				if (animation)
				{
					name = animation->name;
					type = animation->index;
					first_person_name = animation->first_person_name;
				}
				if (name == NONE && first_person_weapon_animation_get(weapon_index, 0xc000073, NULL))
				{
					name = 0xc000073;
					type = 0x1c;
					first_person_name = name;
				}
			}
			if (name == NONE)
			{
				name = 0x500000a;
				type = 0x11;
				first_person_name = name;
			}
		}
		break;
	}
	if (name != NONE)
	{
		c_animation_channel *channel = NULL;

		if (!unit_action_play_facing_animation(unit_index, name, false, NULL, &channel))
		{
			switch (name)
			{
			case 0xc000073:
			case 0xc000075:
			case 0xc000077:
			case 0xe000608:
			case 0xe000609:
			case 0xe00060a:
				if (!unit_action_play_facing_animation(unit_index, 0xe000607, false, NULL, &channel))
					unit_action_play_facing_animation(unit_index, 0x500000a, false, NULL, &channel);
				break;
			case 0xe000607:
				unit_action_play_facing_animation(unit_index, 0x500000a, false, NULL, &channel);
				break;
			}
		}
		unit_set_first_person_state(unit_index, type);
		if (name != 0xa0005bb && name != 0x130005bc)
		{
			s_animation const *animation = NULL;

			if (weapon_index != NONE && first_person_name != NONE)
				animation = first_person_weapon_animation_get(weapon_index, first_person_name, NULL);
			if (!animation && channel)
				animation = channel->animation_channel_get_clip();
			if (animation)
			{
				if (is_biped && target_index != NONE)
					biped_set_melee_target(unit_index, target_index, false);

				long damage_frame = animation_primary_event_frame(animation);
				long end_frame = animation_secondary_event_frame(animation);
				long frame_count = animation->frame_count;

				if (damage_frame != NONE)
					actions->melee_damage_ticks = (char)game_time_seconds_to_ticks(damage_frame * 0.033333335f);
				else
					actions->melee_damage_ticks = NONE;
				if (end_frame != NONE)
					actions->melee_end_ticks = (char)game_time_seconds_to_ticks(end_frame * 0.033333335f);
				else
					actions->melee_end_ticks = NONE;
				real seconds = frame_count * 0.033333335f;

				actions->melee_ticks = unit_action_round(seconds * (real)g_game_time_globals->ticks_per_second);
				result = true;
			}
		}
		else
		{
			if (is_biped)
			{
				long lunge_target_index = NONE;

				if (*(real *)((byte *)unit + 0x1e4) >= 1.0f)
					lunge_target_index = *(long *)((byte *)unit + 0x1c8);
				if (lunge_target_index == NONE || !object_try_get_bounded(lunge_target_index, 3))
					lunge_target_index = target_index;
				if (lunge_target_index != NONE)
					biped_set_melee_target(unit_index, lunge_target_index, true);
			}
			actions->melee_damage_ticks = NONE;
			actions->melee_end_ticks = NONE;
			actions->melee_ticks = unit_action_round((real)g_game_time_globals->ticks_per_second * 2.0f);
			result = true;
		}
		if (result)
		{
			actions->active[0] |= 0x8000000;
			actions->melee_name = name;
			actions->melee_flags = flags;
			/* Forward speed above 90 percent of the player speed at +0x2c gives about half scale.
			   More than 15 airborne ticks override that with full scale for a biped. */
			actions->melee_damage_scale = 0;
			actions->melee_counter = 0;

			byte *melee_globals = *(byte **)((byte *)g_globals_tag + 0x134);

			if (*(real *)(melee_globals + 0x2c) > 0.0f && dot3f(&unit->linear_velocity, &unit->forward) / *(real *)(melee_globals + 0x2c) > 0.9f)
			{
				actions->melee_damage_scale = 0x7f;
			}
			if (unit->object_type == 0 && *((char *)UNIT_ACTION_UNIT_GET(unit_index) + 0x399) > 0xf)
				actions->melee_damage_scale = (char)0xff;
		}
	}
	return result;
}

/* the request for a melee attack of a player (type 27); mode is that of unit_action_start_melee_strike */
struct s_unit_request_melee_attack
{
	long type;
	short mode;
	byte flags;
	byte unknown07;
	long target_index;
	byte unknown0c[0x20 - 0xc];
};

void __stdcall simulation_event_send_melee_start(long unit_index, long target_index, long mode);
void __stdcall unit_strike_melee(long unit_index, long name, byte flags, real scale);

/* Allows another player melee attack (type 27) from the secondary event onward, or only after the attack
   ends if it has no such event. A grenade throw, ride acceleration (state flag 25), weapon flag 9 or weapon
   state 1 or 2 at +0x20c blocks it. The unit drops its second weapon before striking. */
// @retail 0xe9ed0
bool __stdcall unit_action_melee_attack(long unit_index, s_unit_request *request)
{
	s_unit_request_melee_attack *melee = (s_unit_request_melee_attack *)request;
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long weapon_index = unit_action_hand_weapon_get(unit, 0);
	s_record_pool *objects = g_object_headers;
	bool can_melee = true;
	bool result = false;

	if (weapon_index != NONE)
	{
		s_unit_action_unit *weapon = ((s_unit_action_header *)objects->data)[weapon_index & 0xffff].unit;
		byte *s_equipped_weapon_tag = g_tag_instances[weapon->definition_index & 0xffff].bytes;

		if ((TEST_FIELD_BIT((*(dword *)(s_equipped_weapon_tag + 0x12c) >> 9) & 1)) ||
			*((byte *)weapon + 0x20c) == 1 || *((byte *)weapon + 0x20c) == 2)
			can_melee = false;
	}

	s_unit_action_unit *current = ((s_unit_action_header *)objects->data)[unit_index & 0xffff].unit;

	if ((TEST_FIELD_BIT((current->state_flags >> 25) & 1)) || TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(current), 0x16)))
		can_melee = false;
	if (!(TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(current), 0x1b)) &&
		(actions->melee_end_ticks == NONE || actions->melee_counter < actions->melee_end_ticks)) && can_melee)
	{
		unit_action_interrupt(unit_index, 8);
		unit_action_interrupt(unit_index, 0x12);
		unit_action_interrupt(unit_index, 0);
		unit_action_interrupt(unit_index, 0xa);

		s_unit_request stop;

		memset(&stop, 0, sizeof(stop));
		stop.type = 0x13;
		unit_request_dispatch(unit_index, &stop);
		unit_zoom_cancel(unit_index, 0);
		if (unit_action_start_melee_strike(unit_index, melee->mode, melee->target_index, melee->flags))
		{
			simulation_event_send_melee_start(unit_index, melee->target_index, melee->mode);
			result = true;
		}
	}
	return result;
}

/* Runs a melee attack: strikes at its damage tick, and goes on to the attack that follows, if any, when its
   time is up. A lunge also ends when the biped has left physics mode 6 or has at most 0.15 seconds of the
   lunge left, 0.22 in the air. */
// @retail 0xea090
bool __stdcall unit_action_melee_attack_update(long unit_index, long type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	bool result = false;

	if (actions->melee_name != NONE)
	{
		bool finished = false;

		if (actions->melee_counter == actions->melee_damage_ticks)
		{
			unit_strike_melee(unit_index, actions->melee_name, actions->melee_flags,
				(real)(byte)actions->melee_damage_scale * 0.0039215689f);
		}
		if (actions->melee_name == 0xa0005bb || actions->melee_name == 0x130005bc)
		{
			real seconds = actions->melee_name == 0x130005bc ? 0.22f : 0.15f;
			long ticks = unit_action_round_long((real)g_game_time_globals->ticks_per_second * seconds);
			s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

			if (*((byte *)unit + 0x3dc) != 6 || *(long *)((byte *)unit + 0x3ec) < 0 ||
				*(long *)((byte *)unit + 0x3ec) <= ticks)
			{
				finished = true;
			}
		}
		if (++actions->melee_counter < actions->melee_ticks && !finished)
			return true;
		result = unit_action_start_melee_strike(unit_index, 0, NONE, actions->melee_flags);
	}
	if (!result)
	{
		actions->active[0] &= ~0x8000000;
		actions->melee_name = NONE;
	}
	return result;
}

// @retail 0xea1c0
void __stdcall unit_action_melee_attack_interrupted(long unit_index, long type)
{
	UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index))->melee_name = NONE;
}

bool __stdcall vehicle_seat_can_take_unit(long unit_index, long vehicle_index, short seat_index, long *a, bool *b);
void biped_restore_default_physics(long unit_index);
long __stdcall unit_choose_seat_entry_animation(long unit_index, short seat_index, long vehicle_index, long a, long b);
bool object_definition_request_with_bitmaps(long tag_index);
void unit_free_hands_for_seat(long unit_index);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
void __stdcall object_attach_by_markers(long parent_index, long marker_name, long object_index, long a);
void __stdcall vehicle_update_driver_and_gunner(long vehicle_index);
bool weapon_cannot_be_put_away(long weapon_index);
bool game_engine_carrier_can_use_vehicles(void);
quaternionf *quaternion_from_matrix3x3(matrix3x3 const *matrix, quaternionf *out);
void __stdcall object_refresh_nodes_and_bounds(long object_index);
void game_engine_on_vehicle_boarded(long unit_index, long vehicle_index);
void unit_reset_ride_acceleration(long unit_index);
void __stdcall ai_actor_vehicle_entered(long vehicle_index, long actor_index);
void ai_player_vehicle_entered(long player_index, long vehicle_index);
void player_control_point_view(long player_index, vector3f const *forward);
long unit_seat_find_seated_child(long unit_index, short seat_index);

/* Attaches an unparented unit to the seat marker and preserves its initial body position for entry.
   keep_animation skips the entry animation. Without one, animation_reset reports that seating is complete.
   force bypasses the seat check and returns any other occupant's ejection result. */
// @retail 0xea1f0
bool unit_action_attach_to_seat(long unit_index, long vehicle_index, short seat_index, bool keep_animation, long type,
	bool *animation_reset, bool force)
{
	bool reset = false;
	bool result = false;

	if (force || vehicle_seat_can_take_unit(unit_index, vehicle_index, seat_index, NULL, NULL))
	{
		s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
		s_unit_action_unit *const &unit_ref = UNIT_ACTION_HEADER_GET(unit_index)->unit;

		if (unit->parent_object_index == NONE)
		{
			if (UNIT_ACTIONS_GET(unit_ref)->pose_mode != 0)
				unit_action_reset(unit_index);

			s_unit_action_header *header = (s_unit_action_header *)(g_object_headers->data + (unit_index & 0xffff) * 12);

			if ((1 << UNIT_ACTION_HEADER_GET(unit_index)->type) & 1)
			{
				long state = *((byte *)header->unit + 0x3dc);

				if (state == 4 || state == 5)
					biped_restore_default_physics(unit_index);
			}
			unit_action_interrupt(unit_index, 0x1d);
			unit_action_interrupt(unit_index, 0x1c);
			unit_action_interrupt(unit_index, 0x20);
			if (type != 0x1f)
				unit_action_interrupt(unit_index, 0x1f);

			long state_name = NONE;

			if (!keep_animation)
				state_name = unit_choose_seat_entry_animation(unit_index, seat_index, vehicle_index, 0, 0);

			bool is_vehicle = TEST_FIELD_BIT(((1u << UNIT_ACTION_HEADER_GET(unit_index)->type) >> 1) & 1);
			s_unit_action_unit *vehicle = UNIT_ACTION_UNIT_GET(vehicle_index);
			byte *seat = *(byte **)(g_tag_instances[vehicle->definition_index & 0xffff].bytes + 0x1cc) + seat_index * 0xb0;

			if (unit->player_index != NONE)
				object_definition_request_with_bitmaps(unit->definition_index);
			unit_free_hands_for_seat(unit_index);

			s_unit_action_unit *current = UNIT_ACTION_UNIT_GET(unit_index);
			transform4x3f const *field_50 =
				(transform4x3f const *)((byte *)current + *(short *)((byte *)current + 0x116));
			s_object_marker marker;
			transform4x3f relative;

			object_find_markers(vehicle_index, *(long *)(seat + 8), &marker, 1, false);
			{
				transform4x3f inverse;

				matrix4x3_invert(&marker.matrix, &inverse);
				matrix4x3_concatenate(&inverse, field_50, &relative);
			}
			object_attach_by_markers(vehicle_index, *(long *)(seat + 8), unit_index, 0);
			unit->seat_index = seat_index;
			current = UNIT_ACTION_UNIT_GET(unit_index);
			if (current->replication_entity_index != NONE)
				simulation_entity_mark_changed(current->replication_entity_index, 0x800);
			vehicle_update_driver_and_gunner(vehicle_index);

			if (!is_vehicle)
			{
				/* Drop the second weapon and stow an unusable first weapon. A weapon that cannot be
				   stowed is dropped unless the game allows the carrier to use vehicles. */
				unit_request_by_type(unit_index, 0x13);

				long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), 0);

				if (weapon_index == NONE)
				{
					unit_action_reset_weapon_animations(unit_index, true);
				}
				else if (!unit_can_ready_weapon(unit_index, NONE, weapon_index))
				{
					if (weapon_cannot_be_put_away(weapon_index) && !(g_current_game_options->state == 2 && game_engine_carrier_can_use_vehicles()))
					{
						s_unit_request drop;

						drop.type = 9;
						*((bool *)&drop + 4) = true;
						unit_action_drop_weapon(unit_index, &drop);
					}
					else
					{
						unit_action_stow_weapon(unit_index, true);
					}
					unit_action_reset_weapon_animations(unit_index, true);
				}
				long seat_name = *(long *)(seat + 4);

				unit_animation_base_change(unit_index, seat_name, 0x7000101, 0x7000101,
					state_name == NONE ? 0x400000c : state_name, 0.0f, 0, 2);
			}

			byte *seat_transform = (byte *)unit + *(short *)((byte *)unit + 0x10e);
			quaternionf orientation;

			quaternion_from_matrix3x3(&relative.rotation, &orientation);
			*(point3f *)(seat_transform + 0x10) = relative.position;
			*(quaternionf *)seat_transform = orientation;
			if (state_name == NONE)
			{
				object_cancel_pose_blend(unit_index);
				vector3f *seat_velocity = (vector3f *)((byte *)unit + 0x288);
				vector3f *seat_angular_velocity = (vector3f *)((byte *)unit + 0x294);

				seat_velocity->i = 0.0f;
				seat_angular_velocity->i = 0.0f;
				seat_velocity->j = 0.0f;
				seat_angular_velocity->j = 0.0f;
				seat_velocity->k = 0.0f;
				seat_angular_velocity->k = 0.0f;
				reset = true;
			}
			object_refresh_nodes_and_bounds(unit_index);
			game_engine_on_vehicle_boarded(unit_index, vehicle_index);
			unit_zoom_cancel(unit_index, 0);
			unit_reset_ride_acceleration(unit_index);
			*((byte *)unit + 0x258) = 0;
			if (unit->actor_index != NONE)
				ai_actor_vehicle_entered(unit->parent_object_index, unit->actor_index);
			if (unit->player_index != NONE)
				ai_player_vehicle_entered(unit->player_index, unit->parent_object_index);
			if (unit->player_index != NONE && (TEST_FIELD_BIT((*(dword *)seat >> 2) & 1)))
			{
				byte *player = g_player_records->data + (unit->player_index & 0xffff) * 0x21c;

				if (*(short *)(player + 0x28) != NONE)
					player_control_point_view(*(short *)(player + 0x28), (vector3f const *)((byte *)vehicle + 0x150));
			}
			result = true;
			if (force)
			{
				long occupant_index = unit_seat_find_seated_child(vehicle_index, seat_index);

				if (occupant_index != unit_index && occupant_index != NONE)
				{
					s_unit_request exit;

					exit.type = 0x20;
					*((bool *)&exit + 4) = false;
					*((bool *)&exit + 5) = true;
					result = unit_request_dispatch(occupant_index, &exit);
				}
			}
		}
	}

	if (animation_reset)
		*animation_reset = reset;
	return result;
}

void object_hide_or_show(long object_index, bool flag);
void object_get_region_arrays(long object_index, long *state_count, unsigned char **states, long *a, long *b);
void __stdcall vehicle_seat_request_closing(long vehicle_index, long seat_index, bool a, bool b);
void biped_apply_vehicle_seat_impulse(long unit_index, long a);

/* Requests closure after seating. Seat flag 0 hides the rider. Flag 19 with a region index at +0xac
   overrides that choice and hides the rider only for a valid region with a state below 3. */
// @retail 0xea6b0
void __stdcall unit_action_finalize_seat_occupancy(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	if (unit->parent_object_index != NONE && unit->seat_index != NONE)
	{
		byte *seat = unit_action_seat_get(unit);

		object_hide_or_show(unit_index, (bool)(*seat & 1));
		if ((TEST_FIELD_BIT((*(dword *)seat >> 19) & 1)) && *(long *)(seat + 0xac) != NONE)
		{
			unsigned char *states;
			long state_count;
			long choices;
			bool hidden = false;

			object_get_region_arrays(unit->parent_object_index, &state_count, &states, NULL, &choices);
			if (*(long *)(seat + 0xac) < state_count)
				hidden = ((char *)choices)[*(long *)(seat + 0xac) * 8 + 1] < 3;
			object_hide_or_show(unit_index, hidden);
		}
		vehicle_seat_request_closing(unit->parent_object_index, unit->seat_index, 0, 0);
	}
}

/* For the first 0.2 seconds of entry, a biped pushes down on a vehicle attached to another object. */
// @retail 0xea7c0
bool __stdcall unit_action_vehicle_entry_update(long unit_index, long type)
{
	s_unit_action_header *header = UNIT_ACTION_HEADER_GET(unit_index);
	s_unit_action_unit *unit = header->unit;

	if (((1 << header->type) & 1) && 0.2f > (real)*((char *)unit + 0x258) * g_game_time_globals->rate)
	{
		biped_apply_vehicle_seat_impulse(unit_index, 1);
		(*((char *)unit + 0x258))++;
	}
	return true;
}

/* the request to enter a vehicle (type 28) */
struct s_unit_request_vehicle_entry
{
	long type;
	long vehicle_index;
	short seat_index;
	bool keep_animation;
	bool force;
	byte unknown0c[0x20 - 0xc];
};

/* Gets into a vehicle's seat (type 28). While the entry animation runs, the vehicle's closing animation is
   held at its start. */
// @retail 0xea830
bool __stdcall unit_action_vehicle_entry(long unit_index, s_unit_request *request)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	s_unit_request_vehicle_entry *entry = (s_unit_request_vehicle_entry *)request;
	bool result = false;
	bool reset = false;

	if (unit_action_attach_to_seat(unit_index, entry->vehicle_index, entry->seat_index, entry->keep_animation, entry->type,
		&reset, entry->force))
	{
		if (reset)
		{
			unit_action_finalize_seat_occupancy(unit_index, entry->type);
		}
		else
		{
			actions->active[0] |= 0x10000000;
			vehicle_seat_request_closing(unit->parent_object_index, unit->seat_index, 0, 1);
		}
		result = true;
	}
	return result;
}

long unit_animation_mode_from_stance(long object_index, bool alternate, bool no_request);
void vehicle_seat_request_opening(long vehicle_index, long seat_index, bool a, bool b);
short __stdcall unit_find_next_weapon_slot(long unit_index, long state_name, short slot, short direction);
bool __stdcall unit_action_align_to_root(long unit_index, long state_name, long action_name);
void biped_place_after_vehicle_exit(long unit_index, long vehicle_index);
void ai_actor_vehicle_exited(long actor_index, long vehicle_index, long seat_index);
void ai_player_vehicle_exited(long player_index, long vehicle_index, long seat_index);
void damage_on_vehicle_exit(long object_index, long vehicle_index);
void simulation_event_send_vehicle_exit(long unit_index);

/* Takes a unit out of its seat at once: opens the vehicle, puts a weapon back into its hand and stands it up
   where its body is. The next action is idle if hurried, else 0x800001e, that of a biped in the air. */
// @retail 0xea8e0
void __stdcall unit_action_leave_vehicle_seat(long unit_index, bool hurried)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	bool is_vehicle = ((1u << unit->object_type) >> 1) & 1;
	long vehicle_index = unit->parent_object_index;

	if (vehicle_index == NONE || unit->seat_index == NONE)
		return;

	long seat_index = unit->seat_index;
	long state_name = NONE;
	long action_name = NONE;

	if (!is_vehicle)
	{
		state_name = unit_animation_mode_from_stance(unit_index, false, true);
		action_name = hurried ? 0x400000c : 0x800001e;
	}
	vehicle_seat_request_opening(vehicle_index, seat_index, 0, 0);
	*(long *)((byte *)unit + 0x250) = vehicle_index;
	*(long *)((byte *)unit + 0x254) = g_game_time_globals->game_time;
	unit->seat_index = NONE;
	object_detach_from_parent(unit_index);
	object_set_physics_at_rest(unit_index, false);

	object_hide_or_show(unit_index, false);
	s_unit_action_unit *current = UNIT_ACTION_UNIT_GET(unit_index);

	if (current->replication_entity_index != NONE)
		simulation_entity_mark_changed(current->replication_entity_index, 0x800);
	if (!is_vehicle)
	{
		if (unit_inventory_weapon_index(unit_index, UNIT_ACTION_UNIT_GET(unit_index)->current_weapon_index) == NONE)
		{
			unit->weapon_slots[0] = (char)unit_find_next_weapon_slot(unit_index, state_name, NONE, 0);
			unit_action_draw_weapon(unit_index, state_name, false, false, true);
		}
		unit_action_align_to_root(unit_index, state_name, action_name);
	}
	vehicle_update_driver_and_gunner(vehicle_index);
	if (!is_vehicle && unit->object_type == 0)
		biped_place_after_vehicle_exit(unit_index, vehicle_index);
	object_refresh_nodes_and_bounds(unit_index);
	if (unit->actor_index != NONE)
		ai_actor_vehicle_exited(unit->actor_index, vehicle_index, seat_index);
	if (unit->player_index != NONE)
		ai_player_vehicle_exited(unit->player_index, vehicle_index, seat_index);
	damage_on_vehicle_exit(unit_index, vehicle_index);
	unit_reset_ride_acceleration(unit_index);
}

/* Starts a unit's way out of its seat and opens the vehicle. A vehicle in a seat leaves it at once, any other
   unit plays its exit animation (0x400004a); without one the result is false. */
// @retail 0xeaad0
bool unit_action_start_dismount(long unit_index)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	long vehicle_index = unit->parent_object_index;
	bool result = false;

	if (vehicle_index != NONE && unit->seat_index != NONE)
	{
		long seat_index = unit->seat_index;

		unit_free_hands_for_seat(unit_index);
		if (unit->object_type == 1)
		{
			unit_action_leave_vehicle_seat(unit_index, false);
		}
		else
		{
			if (!unit_animation_base_change(unit_index, 0x7000101, 0x7000101, 0x7000101, 0x400004a, 0.0f, 0, 2))
				goto done;
			object_hide_or_show(unit_index, false);
			simulation_event_send_vehicle_exit(unit_index);
		}
		result = true;
		vehicle_seat_request_opening(vehicle_index, seat_index, 0, 0);
	}
done:
	return result;
}

void ai_actor_vehicle_exit_started(long actor_index);

/* Gets out of a vehicle (type 29), unless the unit is getting out, boarding or being thrown out already. The
   byte at +4 of the request makes the exit hurried. */
// @retail 0xeab80
bool __stdcall unit_action_vehicle_exit(long unit_index, s_unit_request *request)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	bool result = false;

	if (!unit_action_active(unit_index, 0x1d) && !unit_action_active(unit_index, 0x1f) &&
		!unit_action_active(unit_index, 0x20))
	{
		unit_action_interrupt(unit_index, 0x1d);
		unit_action_interrupt(unit_index, 0x1c);
		unit_action_interrupt(unit_index, 0x1f);
		unit_action_interrupt(unit_index, 0x20);
		*((byte *)unit + 0x258) = 0;
		if (unit_action_start_dismount(unit_index))
		{
			actions->active[0] |= 0x20000000;
			if (*((bool *)request + 4))
				actions->flags |= 1;
			else
				actions->flags &= ~1;
			if (unit->actor_index != NONE)
				ai_actor_vehicle_exit_started(unit->actor_index);
			result = true;
		}
	}
	return result;
}

transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);

/* Ends a vehicle exit: the unit leaves its seat with the speed that its exit animation has reached. push also
   sets bit 5 at +0x10a of the unit and wakes it. */
// @retail 0xeac90
void __stdcall unit_action_exit_with_velocity(long unit_index, bool hurried, bool push)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	byte *definition = g_tag_instances[unit->definition_index & 0xffff].bytes;
	byte *model = g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes;
	byte *graph = g_tag_instances[*(long *)(model + 4) & 0xffff].bytes;
	s_animation_state *state = (s_animation_state *)((byte *)unit + unit->animation_state_offset);
	vector3f velocity;
	transform4x3f matrix_storage;

	c_animation_in_graph animation_id = state->channels[0].animation_id;

	state->animation_velocity_get(animation_id, state->channels[0].frame_position * 0.033333335f,
		state->channels[0].rate, (long)graph, &velocity);

	transform4x3f *matrix = object_compute_world_transform(unit_index, &matrix_storage);
	vector3f world;

	real scale = matrix->scale;
	real velocity_x = velocity.i;
	real velocity_y = velocity.j;
	real velocity_z = velocity.k;

	if (scale != 1.0f)
	{
		velocity_x *= scale;
		velocity_y *= scale;
		velocity_z *= scale;
	}
	world.i = matrix->up.i * velocity_z + matrix->left.i * velocity_y + matrix->forward.i * velocity_x;
	world.j = matrix->up.j * velocity_z + matrix->left.j * velocity_y + matrix->forward.j * velocity_x;
	world.k = matrix->up.k * velocity_z + matrix->left.k * velocity_y + matrix->forward.k * velocity_x;
	unit_action_leave_vehicle_seat(unit_index, hurried);
	unit->linear_velocity.i += world.i;
	unit->linear_velocity.j += world.j;
	unit->linear_velocity.k += world.k;
	if (push && unit_index != NONE)
	{
		word_flags_set(&UNIT_ACTION_UNIT_GET(unit_index)->vitality_state_flags, 5, true);
		object_wake_with_parents(unit_index);
	}
}

// Finishes a vehicle exit with the stored hurry setting and the motion from the animation.
// @retail 0xeae60
void __stdcall unit_action_complete_dismount(long unit_index, long type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));

	unit_action_exit_with_velocity(unit_index, (bool)(*(byte *)&actions->flags & 1), false);
}

/* Gets out of a vehicle at once, without an animation (type 30). */
// @retail 0xeaea0
bool __stdcall unit_action_vehicle_exit_immediate(long unit_index, s_unit_request *request)
{
	unit_action_leave_vehicle_seat(unit_index, false);
	return true;
}

/* Restarts a replaced exit animation. For the first 0.2 seconds a biped pushes down on a vehicle attached
   to another object. */
// @retail 0xeaeb0
bool __stdcall unit_action_vehicle_exit_update(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	long state_name;
	long action_name;

	unit_animation_get_current_names(unit_index, &action_name, &state_name);
	if (state_name != 0x400004a)
		unit_action_start_dismount(unit_index);
	if (((1 << UNIT_ACTION_HEADER_GET(unit_index)->type) & 1) && 0.2f > (real)*((char *)unit + 0x258) * g_game_time_globals->rate)
	{
		biped_apply_vehicle_seat_impulse(unit_index, 0);
		(*((char *)unit + 0x258))++;
	}
	return true;
}

/* goes through the units in a vehicle's seats, with attached_unit_iterator_next */
struct s_unit_child_iterator
{
	long object_index;
	long unit_index;
	short seat_index;
	long next_index;
};

struct s_damage_object;
s_damage_object *attached_unit_iterator_next(s_unit_child_iterator *iterator);
bool game_is_team_hostile(short team_a, short team_b);

/* Tells whether an actor's unit may board a seat of a vehicle: not if a friend sits in it, nor if another
   boarding seat for it holds a player or a unit that is boarding already. Other units always may. */
// @retail 0xeaf50
bool unit_action_can_board_seat(long unit_index, long vehicle_index, short seat_index)
{
	bool result = true;

	if (UNIT_ACTION_UNIT_GET(unit_index)->actor_index != NONE)
	{
		s_unit_action_unit *vehicle = UNIT_ACTION_UNIT_GET(vehicle_index);
		byte *parent_unit_tag = g_tag_instances[vehicle->definition_index & 0xffff].bytes;
		byte *unit_object = (byte *)object_try_get(unit_index, 3);
		short team = NONE;
		s_unit_child_iterator iterator;
		byte *occupant;

		if (unit_object)
			team = *(short *)(unit_object + 0x138);
		iterator.object_index = vehicle_index;
		iterator.unit_index = NONE;
		iterator.seat_index = NONE;
		iterator.next_index = *(long *)((byte *)vehicle + 0x10);
		for (occupant = (byte *)attached_unit_iterator_next(&iterator); occupant; occupant = (byte *)attached_unit_iterator_next(&iterator))
		{
			if (iterator.seat_index == seat_index)
			{
				byte *other = (byte *)object_try_get(iterator.unit_index, 3);
				short other_team = NONE;

				if (other)
					other_team = *(short *)(other + 0x138);

				if (!game_is_team_hostile(team, other_team))
				{
					result = false;
					break;
				}
			}
			else if (iterator.seat_index != NONE)
			{
				byte *seat = *(byte **)(parent_unit_tag + 0x1cc) + iterator.seat_index * 0xb0;

				if (TEST_FIELD_BIT((*(dword *)seat >> 11) & 1) && *(short *)(seat + 0x3e) == seat_index &&
					(*(long *)(occupant + 0x13c) != NONE || unit_action_active(iterator.unit_index, 0x1f)))
				{
					result = false;
					break;
				}
			}
		}
	}
	return result;
}

void __stdcall simulation_event_send_vehicle_board(long unit_index);

/* Boards the seat of the vehicle that the unit's boarding seat is for (type 31; +0x3e of the seat names it).
   If the unit will take that seat (flag 13) and can steer from it (flag 2), the vehicle opens and the
   player's view turns to the direction the vehicle is meant to face. */
// @retail 0xeb090
bool __stdcall unit_action_vehicle_board(long unit_index, s_unit_request *request)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long vehicle_index = unit->parent_object_index;
	bool result = false;

	if (vehicle_index != NONE)
	{
		s_unit_action_header *vehicle_header = UNIT_ACTION_HEADER_GET(vehicle_index);
		s_unit_action_unit *vehicle = vehicle_header->unit;

		if ((1 << vehicle->object_type) & 3)
		{
			byte *parent_unit_tag = g_tag_instances[vehicle->definition_index & 0xffff].bytes;
			byte *seat = *(byte **)(parent_unit_tag + 0x1cc) + unit->seat_index * 0xb0;

			if (!TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(actions, 0x1f)) && TEST_FIELD_BIT((*(dword *)seat >> 11) & 1))
			{
				short board_seat_index = *(short *)(seat + 0x3e);

				if (board_seat_index != NONE)
				{
					if (unit_action_can_board_seat(unit_index, vehicle_index, board_seat_index))
					{
						unit_action_interrupt(unit_index, 0x1d);
						unit_action_interrupt(unit_index, 0x1c);
						unit_action_interrupt(unit_index, 0x1f);
						unit_action_interrupt(unit_index, 0x20);
						if (unit_animation_play_name(unit_index, 0x50000c3, 0.0f, NULL, 0))
						{
							actions->active[0] |= 0x80000000;
							*((byte *)unit + 0x258) = 0;
							simulation_event_send_vehicle_board(unit_index);
							if ((TEST_FIELD_BIT((*(dword *)seat >> 13) & 1)) &&
								(TEST_FIELD_BIT((*(dword *)(*(byte **)(parent_unit_tag + 0x1cc) + *(short *)(seat + 0x3e) * 0xb0) >> 2) & 1)))
							{
								vehicle_seat_request_opening(vehicle_index, *(short *)(seat + 0x3e), 0, 0);
								if (unit->player_index != NONE)
								{
									s_event_player *player = event_player_get(unit->player_index);

									if (player->local_index != NONE)
										player_control_point_view(player->local_index, (vector3f const *)((byte *)vehicle + 0x150));
								}
							}
							result = true;
							vehicle_update_driver_and_gunner(vehicle_index);
						}
					}
				}
			}
		}
	}
	return result;
}

bool __stdcall unit_eject_boarded_occupant(long unit_index, bool a, bool b);
long unit_animation_get_event_phase(long object_index, bool first);

/* Ends a boarding. If the boarding seat has flag 13, the occupant is thrown out and the unit takes the seat;
   otherwise the unit only leaves its own. */
// @retail 0xeb270
void __stdcall unit_action_complete_boarding_transfer(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	if (unit->parent_object_index == NONE || unit->seat_index == NONE)
		return;

	long vehicle_index = unit->parent_object_index;
	byte *seat = unit_action_seat_get(unit);

	if (*(short *)(seat + 0x3e) == NONE)
		return;
	if (TEST_FIELD_BIT((*(dword *)seat >> 13) & 1))
	{
		unit_eject_boarded_occupant(unit_index, 0, 1);
		unit_action_leave_vehicle_seat(unit_index, true);
		unit_action_attach_to_seat(unit_index, vehicle_index, *(short *)(seat + 0x3e), true, type, NULL, false);
		unit_action_finalize_seat_occupancy(unit_index, type);
	}
	else
	{
		unit_action_leave_vehicle_seat(unit_index, true);
	}
}

/* For the first 0.2 seconds a boarding biped pushes down on a vehicle attached to another object. Requests
   ejection from the primary event frame onward, or immediately if there is no such event. */
// @retail 0xeb340
bool __stdcall unit_action_vehicle_board_update(long unit_index, long type)
{
	s_unit_action_header *header = UNIT_ACTION_HEADER_GET(unit_index);
	s_unit_action_unit *unit = header->unit;

	if (((1 << header->type) & 1) && 0.2f > (real)*((char *)unit + 0x258) * g_game_time_globals->rate)
	{
		biped_apply_vehicle_seat_impulse(unit_index, 1);
		(*((char *)unit + 0x258))++;
	}
	if (unit_animation_get_event_phase(unit_index, true) != 2)
		unit_eject_boarded_occupant(unit_index, 0, 0);
	return true;
}

/* Ejects a rider (type 32). An animated ejection saves request byte +4 as the push flag for
   unit_action_exit_with_velocity. Byte +5 forces immediate ejection even during another ejection and uses
   the stored push flag without updating it. */
// @retail 0xeb3c0
bool __stdcall unit_action_vehicle_ejection(long unit_index, s_unit_request *request)
{
	bool result = false;
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long vehicle_index = unit->parent_object_index;
	if (vehicle_index == NONE || unit->seat_index == NONE)
		goto done;
	if (*((bool *)request + 5))
		unit_action_interrupt(unit_index, 0x20);
	if (!UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index)), 0x20))
	{
		unit_action_interrupt(unit_index, 0x1d);
		unit_action_interrupt(unit_index, 0x1c);
		unit_action_interrupt(unit_index, 0x1f);
		unit_action_interrupt(unit_index, 0x1b);
		unit_action_interrupt(unit_index, 0x1a);
		unit_action_interrupt(unit_index, 0x16);
		if (*((bool *)request + 5))
		{
			unit_action_finish(unit_index, 0x20);
			result = true;
		}
		else if (unit_animation_base_change(unit_index, 0x7000101, 0x7000101, 0x7000101, 0x80000c4, 0.0f, 0, 2))
		{
			if (*((bool *)request + 4))
				actions->flags |= 2;
			else
				actions->flags &= ~2;
			bit_vector_set(actions->active, 0x20, true);
			result = true;
		}
		if (result)
			vehicle_update_driver_and_gunner(vehicle_index);
	}
done:
	return result;
}

void player_block_vehicle_entry(long player_index);

// Ejects the rider with the stored push flag and forces a hard landing for a biped.
// Outside game mode 4, a player cannot enter a vehicle again for two seconds.
// @retail 0xeb520
void __stdcall unit_action_finish_forced_dismount(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	bool push = ((dword)UNIT_ACTIONS_GET(unit)->flags >> 1) & 1;

	if (unit->player_index != NONE)
		player_block_vehicle_entry(unit->player_index);
	unit_action_exit_with_velocity(unit_index, false, push);
	if ((1 << UNIT_ACTION_HEADER_GET(unit_index)->type) & 1)
	{
		word *flags = (word *)((byte *)UNIT_ACTION_UNIT_GET(unit_index) + 0x348);

		*flags |= 0x40;
	}
}

// Ends the ejection when its animation no longer plays.
// @retail 0xeb5a0
bool __stdcall unit_action_vehicle_ejection_update(long unit_index, long type)
{
	bool result = unit_animation_is_playing_name(unit_index, 0x80000c4);

	if (!result)
		unit_action_finish_forced_dismount(unit_index, type);
	return result;
}

struct s_unit_request_vehicle_flip
{
	long type;
	long flipper_index;
};

struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
};

__declspec(noinline) bool vehicle_is_overturned(long object_index);
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);

/* Turns an overturned vehicle back over (type 33); vehicle_update_flip_recovery does the turning. The way it
   goes (+0x34d) is 1 or 2 about its forward axis, by the side the flipping unit is on, and 3 or 4 about its
   side axis when it stands on end. The flipping unit notes the vehicle and the time, and answers for the
   damage that the vehicle does. */
// @retail 0xeb5d0
bool __stdcall unit_action_vehicle_flip(long unit_index, s_unit_request *request)
{
	bool result = false;
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	if (unit->object_type == 1)
	{
		if (vehicle_is_overturned(unit_index))
		{
			s_unit_request_vehicle_flip *flip = (s_unit_request_vehicle_flip *)request;
			s_damage_owner owner;
			long flipper_index = flip->flipper_index;

			if (flipper_index != NONE)
			{
				byte *flipper = (byte *)UNIT_ACTION_UNIT_GET(flipper_index);

				*(long *)(flipper + 0x250) = unit_index;
				*(long *)(flipper + 0x254) = g_game_time_globals->game_time;
			}
			if ((real)fabs(unit->forward.k) > 0.70710677f)
			{
				*((byte *)unit + 0x34d) = (byte)((0.0f > unit->forward.k) + 3);
			}
			else if (flipper_index != NONE)
			{
				transform4x3f unit_matrix_storage;
				transform4x3f flipper_matrix_storage;
				vector3f offset;
				vector3f side;

				vector3d_from_points3d(&object_compute_world_transform(flipper_index, &flipper_matrix_storage)->position,
					&object_compute_world_transform(unit_index, &unit_matrix_storage)->position, &offset);
				side.k = g_real_math_up3d->i * offset.j - g_real_math_up3d->j * offset.i;
				side.j = g_real_math_up3d->k * offset.i - g_real_math_up3d->i * offset.k;
				side.i = g_real_math_up3d->j * offset.k - g_real_math_up3d->k * offset.j;
				*((byte *)unit + 0x34d) = (byte)((dot3f(&side, &unit->forward) > 0.0f) + 1);
			}
			else
			{
				*((byte *)unit + 0x34d) = 1;
			}
			word *flags = (word *)((byte *)unit + 0x348);
			*flags |= 0x40;
			*((byte *)unit + 0x34e) = 0;

			object_get_damage_owner(flip->flipper_index, &owner);

			byte *current = (byte *)UNIT_ACTION_UNIT_GET(unit_index);

			*(long *)(current + 0xc8) = owner.object_index;
			*(long *)(current + 0xc4) = owner.player_index;
			*(short *)(current + 0xc2) = owner.team;
			result = true;
		}
	}
	return result;
}

// Returns the physics mode of a biped: 1 walking, 2 flying, 3 a ragdoll, 4 moved by an animation, 5
// climbing, 6 a melee lunge.
// @retail 0xe5670
long biped_get_physics_mode(long unit_index)
{
	return *((byte *)UNIT_ACTION_UNIT_GET(unit_index) + 0x3dc);
}

void __stdcall object_detach_by_type(long unit_index);
void __stdcall biped_begin_vertical_movement(long unit_index, point3f const *point);
bool __stdcall unit_action_start_positioned_pose(long unit_index, long state_name, long mode, long action_name, point3f const *point,
	vector3f const *facing);

/* the request to start climbing (type 34) */
struct s_unit_request_move
{
	long type;
	point3f point;
	point2f facing;
	bool immediate;
	byte unknown19[0x20 - 0x19];
};

/* Starts to climb at a point (type 34): at once, which drops all other actions, or with an animation that
   leads into it. */
// @retail 0xeb7e0
bool __stdcall unit_action_enter_vertical_movement(long unit_index, s_unit_request *request)
{
	bool result = false;
	s_unit_request_move *move = (s_unit_request_move *)request;
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);

	if (unit->parent_object_index == NONE)
	{
		if (move->immediate)
		{
			vector3f facing;

			vector3f_assign(&facing, move->facing.x, move->facing.y, 0.0f);
			object_detach_by_type(unit_index);
			if (vector3f_normalize_get_length(&facing) > 0.0f)
				object_set_position_and_axes(unit_index, NULL, &facing, g_real_math_up3d, NULL, false);
			biped_begin_vertical_movement(unit_index, &move->point);

			s_unit_actions *current = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));

			memset(current->active, 0, sizeof(current->active));
			current->pose_mode = 0;
			result = true;
		}
		else if (!(bit_vector_test(actions->active, move->type)))
		{
			vector3f facing;

			vector3f_assign(&facing, move->facing.x, move->facing.y, 0.0f);
			if (unit_action_start_positioned_pose(unit_index, 0x50000cb, 1, 0x60000cc, &move->point, &facing))
			{
				bit_vector_set(actions->active, move->type, true);
				result = true;
			}
		}
	}
	return result;
}

bool unit_animation_get_start_matrix(long unit_index, long state_name, long action_name, long a, transform4x3f *matrix, bool flag);

/* Runs when the animation that leads into a climb has ended: starts the climb where the animation has left
   the unit, and corrects its root node so that the body does not move. */
// @retail 0xeb960
void __stdcall unit_action_vertical_entry_finished(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	transform4x3f nodes = *(transform4x3f *)((byte *)unit + *(short *)((byte *)unit + 0x116));
	transform4x3f matrix;
	transform4x3f inverse;
	transform4x3f moved;
	transform4x3f object_matrix;
	transform4x3f object_inverse;
	quaternionf orientation;

	unit_action_restore_after_pose(unit_index, 0x50000cb, 0x400000c);
	if (!unit_animation_get_start_matrix(unit_index, 0x50000cb, 0x400000c, 3, &matrix, false))
		return;
	matrix4x3_invert(&matrix, &inverse);
	matrix4x3_concatenate(&nodes, &inverse, &moved);
	biped_begin_vertical_movement(unit_index, &moved.position);

	s_unit_action_unit *current = UNIT_ACTION_UNIT_GET(unit_index);
	byte *seat_transform = (byte *)current + *(short *)((byte *)current + 0x10e);

	object_compute_world_transform(unit_index, &object_matrix);
	matrix4x3_invert(&object_matrix, &object_inverse);
	matrix4x3_concatenate(&object_inverse, &nodes, &matrix);
	quaternion_from_matrix3x3(&matrix.rotation, &orientation);
	*(point3f *)(seat_transform + 0x10) = matrix.position;
	*(quaternionf *)seat_transform = orientation;
}

/* Ends a climb with an animation (type 35), to the point at +0x14 and the facing at +8 of the request. */
// @retail 0xebaa0
bool __stdcall unit_action_exit_vertical_movement(long unit_index, s_unit_request *request)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	bool result = false;

	if (!(actions->active[request->type >> 5] & (1 << (request->type & 0x1f))) &&
		unit_action_start_positioned_pose(unit_index, 0x50000cb, 1, 0x60000cd, (point3f const *)((byte *)request + 0x14),
		(vector3f const *)((byte *)request + 8)))
	{
		actions->active[request->type >> 5] |= 1 << (request->type & 0x1f);
		result = true;
	}
	return result;
}

/* the direction a unit faces in the world, also while it is attached to another object */
PRIVATE __forceinline void unit_action_seat_facing_get(s_unit_action_unit *unit, vector3f *facing)
{
	if (unit->parent_object_index == NONE)
	{
		*facing = unit->forward;
	}
	else
	{
		s_unit_action_unit *parent = UNIT_ACTION_UNIT_GET(unit->parent_object_index);
		transform4x3f const *matrix = (transform4x3f const *)((byte *)parent +
			*(short *)((byte *)parent + 0x116) + *((char *)unit + 0x18) * 0x34);

		matrix_transform_vector(matrix, &unit->forward, facing);
	}
}

/* The request to take cover (type 36) or to peek from it (type 37). mode 1 to 3 is the kind of cover; 0 goes
   from the present pose to the one that belongs to it. */
struct s_unit_request_seat_animation
{
	long type;
	point3f point;
	vector3f facing;
	short mode;
	byte unknown1e[2];
};

/* Takes cover (type 36). A unit that is peeking (pose mode 7), or a request with mode 0, goes back into the
   cover that the present pose belongs to, where the unit is. The test for NONE after the switch is written
   this way to match the original's code. */
// @retail 0xebb40
bool __stdcall unit_action_take_cover(long unit_index, s_unit_request *request)
{
	bool result = false;
	{
		s_unit_request_seat_animation *seat_request = (s_unit_request_seat_animation *)request;
		s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
		short mode = seat_request->mode;
		point3f point;
		vector3f facing;
		long state_name;
		long context;

		if (mode != 0 && UNIT_ACTIONS_GET(unit)->pose_mode != 7)
		{
			point = seat_request->point;
			facing = seat_request->facing;
			context = 0x5000049;
			switch (mode)
			{
			case 1:
				state_name = 0x110001b4;
				break;
			case 2:
				state_name = 0x120001b5;
				break;
			case 3:
				state_name = 0xc0006c3;
				break;
			default:
				goto done;
			}
		}
		else
		{
			object_get_world_position(unit_index, &point);
			unit_action_seat_facing_get(unit, &facing);
			context = 0x400000c;

			long field_c_4;
			long current_action;

			if (!unit_animation_get_current_names(unit_index, &current_action, &field_c_4))
				goto done;
			switch (current_action)
			{
			case 0xb0006c4:
				state_name = 0xc0006c3;
				break;
			case 0x10000229:
				state_name = 0x110001b4;
				break;
			case 0x1100022a:
				state_name = 0x120001b5;
				break;
			default:
				state_name = NONE;
				break;
			}
			if (state_name == NONE)
				goto done;
		}
		result = unit_action_start_positioned_pose(unit_index, state_name, 6, context, &point, &facing);
	}
done:
	return result;
}

/* Peeks from cover (type 37). A unit in cover (pose mode 6), or a request with mode 0, takes the peeking pose
   that belongs to the present one, where the unit is. The test for NONE after the switch is written this way
   to match the original's code. */
// @retail 0xebd30
bool __stdcall unit_action_peek_from_cover(long unit_index, s_unit_request *request)
{
	bool result = false;
	{
		s_unit_request_seat_animation *seat_request = (s_unit_request_seat_animation *)request;
		s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
		short mode = seat_request->mode;
		point3f point;
		vector3f facing;
		long state_name;
		long context;

		if (mode != 0 && UNIT_ACTIONS_GET(unit)->pose_mode != 6)
		{
			point = seat_request->point;
			facing = seat_request->facing;
			context = 0x5000049;
			switch (mode)
			{
			case 1:
				state_name = 0x10000229;
				break;
			case 2:
				state_name = 0x1100022a;
				break;
			case 3:
				state_name = 0xb0006c4;
				break;
			default:
				goto done;
			}
		}
		else
		{
			object_get_world_position(unit_index, &point);
			unit_action_seat_facing_get(unit, &facing);
			context = 0x400000c;

			long field_c_4;
			long current_action;

			if (!unit_animation_get_current_names(unit_index, &current_action, &field_c_4))
				goto done;
			switch (current_action)
			{
			case 0xc0006c3:
				state_name = 0xb0006c4;
				break;
			case 0x110001b4:
				state_name = 0x10000229;
				break;
			case 0x120001b5:
				state_name = 0x1100022a;
				break;
			default:
				state_name = NONE;
				break;
			}
			if (state_name == NONE)
				goto done;
		}
		result = unit_action_start_positioned_pose(unit_index, state_name, 7, context, &point, &facing);
	}
done:
	return result;
}

/* Goes into a pose where the unit is (type 38): the pose mode is at +4 of the request, the animation mode at
   +8. */
// @retail 0xebf20
bool __stdcall unit_action_play_named_pose(long unit_index, s_unit_request *request)
{
	point3f point;
	vector3f facing;

	object_get_world_position(unit_index, &point);
	unit_action_seat_facing_get(UNIT_ACTION_UNIT_GET(unit_index), &facing);

	long state_name = *(long *)((byte *)request + 8);
	long mode = *(long *)((byte *)request + 4);

	return unit_action_start_positioned_pose(unit_index, state_name, mode, 0x5000049, &point, &facing);
}

/* Leaves a pose (type 39) with the exit animation, or at once if the unit has none. */
// @retail 0xec050
bool __stdcall unit_action_exit_pose(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index))->pose_mode != 0)
	{
		if (unit_animation_base_change(unit_index, 0x7000101, 0x7000101, 0x7000101, 0x400004a, 0.1f, 0, 0))
			result = true;
		else
			unit_action_restore_after_pose(unit_index, 0x6000086, 0x400000c);
	}
	return result;
}

void __stdcall object_physics_add_to_world(long unit_index);

/* Ends a pose. A biped goes into the given mode and action with its default physics, faces the way the pose
   has turned it, and gets its root node corrected so that the body does not move. Any other unit goes back
   into the physics world and into the idle animation, whatever mode and action were asked for. */
// @retail 0xec0d0
void __stdcall unit_action_restore_after_pose(long unit_index, long state_name, long action_name)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);

	if (unit->object_type == 0)
	{
		s_unit_action_unit *current = UNIT_ACTION_UNIT_GET(unit_index);
		transform4x3f nodes = *(transform4x3f *)((byte *)current + *(short *)((byte *)current + 0x116));
		transform4x3f matrix;

		if (unit_animation_get_start_matrix(unit_index, state_name, action_name, 3, &matrix, false))
		{
			transform4x3f inverse;
			vector3f facing;

			matrix4x3_invert(&matrix, &inverse);
			matrix4x3_concatenate(&nodes, &inverse, &matrix);
			facing = matrix.forward;
			facing.k = 0.0f;
			if (vector3f_normalize_get_length(&facing) > 0.0f)
				object_set_position_and_axes(unit_index, NULL, &facing, g_real_math_up3d, NULL, false);
		}
		biped_restore_default_physics(unit_index);
		unit_animation_base_change(unit_index, state_name, 0x7000101, 0x7000101, action_name, 0.0f, 0, 2);

		{
			byte *seat_transform = (byte *)unit + *(short *)((byte *)unit + 0x10e);
			transform4x3f object_matrix;
			transform4x3f object_inverse;
			quaternionf orientation;

			object_compute_world_transform(unit_index, &object_matrix);
			matrix4x3_invert(&object_matrix, &object_inverse);
			matrix4x3_concatenate(&object_inverse, &nodes, &matrix);
			quaternion_from_matrix3x3(&matrix.rotation, &orientation);
			*(point3f *)(seat_transform + 0x10) = matrix.position;
			*(quaternionf *)seat_transform = orientation;
			object_refresh_nodes_and_bounds(unit_index);
		}
		actions->pose_mode = 0;
	}
	else
	{
		if (!TEST_FIELD_BIT((unit->havok_state_flags >> 6) & 1))
			object_physics_add_to_world(unit_index);
		unit_action_align_to_root(unit_index, 0x6000086, 0x400000c);
		actions->pose_mode = 0;
	}
}

// Returns the unit to its normal idle stance when a pose or movement animation ends.
// @retail 0xec2b0
void __stdcall unit_action_pose_exit_finished(long unit_index, long type)
{
	unit_action_restore_after_pose(unit_index, 0x6000086, 0x400000c);
}

/* Leaves a pose in order to fly (type 40). */
// @retail 0xec2d0
bool __stdcall unit_action_resume_flight(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (unit_action_exit_pose(unit_index, request))
	{
		dword *active = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index))->active;

		active[1] |= 0x100;
		result = true;
	}
	return result;
}

void biped_set_flying_physics(long unit_index);

/* Goes into the flying mode, with flying physics for a biped. The test is repeated to match the original's
   code. */
// @retail 0xec330
void __stdcall unit_action_resume_flight_finished(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	unit_action_restore_after_pose(unit_index, 0x6000542, 0x400000c);
	if (unit->object_type == 0)
	{
		if (unit->object_type == 0)
			biped_set_flying_physics(unit_index);
	}
}

/* Starts to smash an obstacle (type 41): the way it goes is at +4 of the request (0 ahead, 1 left, 2 right),
   its object at +8. The blow falls at the event of the animation, or after 0.8 seconds if that has none. A
   unit without the animation turns to its aim and strikes after two ticks. */
// @retail 0xec380
bool __stdcall unit_action_smash_obstacle(long unit_index, s_unit_request *request)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	long mode = *(short *)((byte *)request + 4);
	long name = NONE;

	if (mode >= 0)
	{
		if (mode > 1)
		{
			if (mode == 2)
				name = 0xb00022e;
		}
		else
			name = 0xa00022d;
	}
	if (name == NONE)
		return false;

	c_animation_channel *channel = NULL;

	unit_action_interrupt(unit_index, 8);
	unit_action_interrupt(unit_index, 0x12);
	unit_action_interrupt(unit_index, 0);
	unit_action_interrupt(unit_index, 0xa);
	if (unit_animation_play_name(unit_index, name, 0.267f, &channel, 0))
	{
		real event_time = channel->get_event_time();

		actions->point_mode = *((byte *)request + 4);
		actions->point_target = *(long *)((byte *)request + 8);
		if (event_time >= 0.0f)
			actions->point_ticks = (short)unit_action_round_long((real)g_game_time_globals->ticks_per_second * event_time);
		else
			actions->point_ticks = (short)unit_action_round_long((real)g_game_time_globals->ticks_per_second * 0.8f);
		bit_vector_set(actions->active, 41, true);
		return true;
	}
	unit_action_face_aim(unit_index);
	actions->point_mode = *((byte *)request + 4);
	actions->point_target = *(long *)((byte *)request + 8);
	actions->point_ticks = 2;
	bit_vector_set(actions->active, 41, true);
	return true;
}

struct s_damage_event
{
	long definition_index;
	dword flags;
	s_damage_owner owner;
	long owner_object_index;
	long unknown18;
	s_location location;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	byte unknown58[0x7c - 0x58];
	short material_index;
	short unknown7e;
	byte unknown80[4];
	byte attack_category;
	byte unknown85[3];
};

struct s_small_index;
void damage_event_initialize(s_damage_event *data, long definition_index);
void __stdcall damage_apply_to_object(s_damage_event *data, long object_index, short node_index, short hit_region_index, short region_entry_index,
	vector3f const *impact_normal);
long object_get_root(long object_index);
short havok_component_main_body_index(const s_small_index *data);
long physics_model_get_body_material(long tag_index, long body_index, short *material_index);
void material_effects_play(long tag_index, long object_index, long index, long variant, c_surface_material_index material,
	point3f const *point, vector3f const *forward, long effect_value, s_location const *location, real scale);
extern short g_havok_default_material_index;
extern vector3f *g_real_math_down3d;

/* Strikes the obstacle when the time is up, if it is still in front of the unit: applies the damage that the
   unit's definition has for it, upward and the way asked for. A biped also plays its impact effect. */
// @retail 0xec4f0
bool __stdcall unit_action_smash_obstacle_update(long unit_index, long type)
{
	bool result = true;
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_definition *unit_tag = (s_unit_definition *)g_tag_instances[unit->definition_index & 0xffff].bytes;
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long target_index = actions->point_target;

	actions->point_ticks--;
	if (target_index == NONE)
	{
		result = false;
	}
	else if (actions->point_ticks <= 0)
	{
		byte *target = (byte *)object_try_get(target_index, NONE);

		if (target)
		{
			s_object_definition *target_definition = (s_object_definition *)g_tag_instances[*(long *)target & 0xffff].bytes;
			s_unit_action_unit *root = UNIT_ACTION_UNIT_GET(object_get_root(target_index));
			vector3f direction = unit->forward;
			point3f target_center;
			point3f unit_center;

			direction.k = 0.0f;
			if (vector3f_normalize_get_length(&direction) != 0.0f)
			{
				vector3f perpendicular;

				perpendicular.i = 0.0f - direction.j;
				perpendicular.j = direction.i;
				perpendicular.k = 0.0f;

				object_get_world_position(target_index, &target_center);
				object_get_world_position(unit_index, &unit_center);
				if ((target_center.x - unit_center.x) * direction.i + ((target_center.z - unit_center.z) * direction.k +
					(target_center.y - unit_center.y) * direction.j) > 0.0f)
				{
					switch (actions->point_mode)
					{
					case 0:
						vector3f_scale(&direction, 3.0f, &direction);
						break;
					case 1:
					{
						vector3f ahead;

						vector3f_scale(&perpendicular, 3.0f, &perpendicular);
						vector3f_scale(&direction, 0.3f, &ahead);
						vector3f_add(&ahead, &perpendicular, &direction);
						break;
					}
					case 2:
					{
						vector3f ahead;

						vector3f_scale(&perpendicular, -3.0f, &perpendicular);
						vector3f_scale(&direction, 0.3f, &ahead);
						vector3f_add(&ahead, &perpendicular, &direction);
						break;
					}
					}
					direction.k = 1.5f;

					vector3f shove = direction;

					if (vector3f_normalize_get_length(&shove) != 0.0f)
					{
						if (unit_tag->unit.boarding_melee.obstacle_smash_damage.tag_index != NONE)
						{
							s_damage_event damage;

							damage.material_index = NONE;
							damage_event_initialize(&damage, unit_index);
							damage.attack_category = 3;
							damage.scale = 1.0f;
							object_get_damage_owner(unit_index, &damage.owner);
							damage.definition_index = unit_tag->unit.boarding_melee.obstacle_smash_damage.tag_index;
							damage.owner_object_index = unit_index;
							damage.position = unit_center;
							damage.origin = unit_center;
							damage.direction = direction;
							vector3f_normalize_get_length(&damage.direction);
							damage.node_direction = damage.direction;
							damage_apply_to_object(&damage, actions->point_target, NONE, NONE, NONE, NULL);
						}

						if (((1 << *(byte *)unit_tag) & 1) && root->havok_component_index != NONE)
						{
							s_object_definition *definition = (s_object_definition *)g_tag_instances[unit->definition_index & 0xffff].bytes;
							byte *model = g_tag_instances[definition->model_tag_index & 0xffff].bytes;

							if (*(long *)(model + 0x24) != NONE)
							{
								s_havok_component *component = havok_component_get(root->havok_component_index);
								c_surface_material_index material_index(g_havok_default_material_index);
								long rigid_body_index = havok_component_main_body_index((s_small_index const *)component);

								if (rigid_body_index != NONE)
								{
									if (component->rigid_bodies[rigid_body_index].node_count > 0)
									{
										long node_index = component->rigid_bodies[rigid_body_index].nodes[0];

										if (node_index != NONE)
										{
											vector3f impulse;
											byte strength;

											vector3f_scale(&shove, -1.0f, &impulse);
											physics_model_get_body_material(*(long *)(model + 0x24), node_index, &material_index.m_index);
											strength = target_definition->impact_sound_size;
											if (strength > definition->impact_sound_size)
												strength = definition->impact_sound_size;
											material_effects_play(definition->footstep_effects.tag_index, unit_index, 0xb, strength, material_index,
												&unit_center, &impulse, (long)g_real_math_down3d, (s_location const *)((byte *)unit + 0x28), 1.0f);
										}
									}
								}
							}
						}
					}
				}
			}
		}
		result = false;
	}
	return result;
}

/* Vaults over an obstacle (type 42), from the point at +4 and with the facing at +0x10 of the request. */
// @retail 0xec940
bool __stdcall unit_action_vault_obstacle(long unit_index, s_unit_request *request)
{
	return unit_action_start_positioned_pose(unit_index, 0x5000281, 2, 0x5000049, (point3f const *)((byte *)request + 4),
		(vector3f const *)((byte *)request + 0x10));
}

/* Climbs onto an obstacle (type 43), from the point at +4 and with the facing at +0x10 of the request. */
// @retail 0xec970
bool __stdcall unit_action_climb_onto_obstacle(long unit_index, s_unit_request *request)
{
	return unit_action_start_positioned_pose(unit_index, 0x5000534, 1, 0x5000049, (point3f const *)((byte *)request + 4),
		(vector3f const *)((byte *)request + 0x10));
}

/* Takes off to fly (type 44): at once if the byte at +4 of the request is set, else with an animation. */
// @retail 0xec9a0
bool __stdcall unit_action_takeoff(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (*((bool *)request + 4))
	{
		if (unit_animation_base_change(unit_index, 0x6000542, 0x7000101, 0x7000101, 0x400000c, 0.2f, 0, 0))
		{
			biped_set_flying_physics(unit_index);
			result = true;
		}
	}
	else
	{
		point3f point;
		vector3f facing;

		object_get_world_position(unit_index, &point);
		unit_action_seat_facing_get(UNIT_ACTION_UNIT_GET(unit_index), &facing);
		result = unit_action_start_positioned_pose(unit_index, 0x6000542, 3, 0x7000543, &point, &facing);
	}
	return result;
}

void character_physics_set_mode(void *state, long a);

/* Puts a biped at a point, in physics mode 4, which lets its animation move it. A landing under way ends. */
// @retail 0xe5690
void __stdcall biped_begin_animated_pose(long unit_index, point3f const *point)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	*(short *)((byte *)unit + 0x34c) = NONE;
	*((byte *)unit + 0x34e) = 0;
	*((byte *)unit + 0x34f) = 0;

	character_physics_set_mode((byte *)unit + 0x3dc, 4);
	object_set_position_and_axes(unit_index, point, NULL, NULL, NULL, false);
}

/* Does the same with physics mode 5, for a climb. */
// @retail 0xe56f0
void __stdcall biped_begin_vertical_movement(long unit_index, point3f const *point)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	*(short *)((byte *)unit + 0x34c) = NONE;
	*((byte *)unit + 0x34e) = 0;
	*((byte *)unit + 0x34f) = 0;

	character_physics_set_mode((byte *)unit + 0x3dc, 5);
	object_set_position_and_axes(unit_index, point, NULL, NULL, NULL, false);
}

/* Puts a biped in physics mode 2, to fly. A landing under way ends. */
// @retail 0xe5750
void biped_set_flying_physics(long unit_index)
{
	byte *unit = (byte *)UNIT_ACTION_UNIT_GET(unit_index);

	character_physics_set_mode(unit + 0x3dc, 2);
	*(short *)(unit + 0x34c) = NONE;
	unit[0x34e] = 0;
	unit[0x34f] = 0;
}

// Goes into the flying mode, with flying physics, when the takeoff animation has ended.
// @retail 0xecb20
void __stdcall unit_action_enable_hover_after_takeoff(long unit_index, long type)
{
	unit_action_restore_after_pose(unit_index, 0x6000542, 0x400000c);

	byte *unit = (byte *)UNIT_ACTION_UNIT_GET(unit_index);

	character_physics_set_mode(unit + 0x3dc, 2);
	*(short *)(unit + 0x34c) = NONE;
	unit[0x34e] = 0;
	unit[0x34f] = 0;
}

/* Lands a flying unit (type 47) at the point at +4 with the facing at +0x10. If the landing animation does
   not start, a biped tries to switch to idle. Only a successful switch clears its actions and restores
   walking physics on this path. */
// @retail 0xecb80
bool __stdcall unit_action_land(long unit_index, s_unit_request *request)
{
	bool result = unit_action_start_positioned_pose(unit_index, 0x6000542, 4, 0x400069d, (point3f const *)((byte *)request + 4),
		(vector3f const *)((byte *)request + 0x10));

	if (UNIT_ACTION_HEADER_GET(unit_index)->type == 0)
	{
		long state_name;
		long action_name;

		unit_animation_get_current_names(unit_index, &action_name, &state_name);
		if (!result || state_name != 0x400069d)
		{
			if (unit_animation_base_change(unit_index, 0x6000086, 0x7000101, 0x7000101, 0x400000c, 8.0f, 0, 0))
			{
				s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));

				memset(actions->active, 0, sizeof(actions->active));
				actions->pose_mode = 0;
				character_physics_set_mode((byte *)UNIT_ACTION_UNIT_GET(unit_index) + 0x3dc, 1);
				result = true;
			}
			else
			{
				result = false;
			}
		}
	}
	return result;
}

// Returns the unit to idle, and a biped to walking physics, when the landing animation has ended.
// @retail 0xecc70
void __stdcall unit_action_restore_walking_after_flight(long unit_index, long type)
{
	unit_action_restore_after_pose(unit_index, 0x6000086, 0x400000c);

	s_unit_action_header *header = UNIT_ACTION_HEADER_GET(unit_index);

	if (header->type == 0)
		character_physics_set_mode((byte *)header->unit + 0x3dc, 1);
}

/* Perches (type 45) at the point at +8 and with the facing at +0x14 of the request. The short at +4 chooses
   the pose; 0 and 1 are for an aim to one side or the other. A biped that an animation moves or that climbs
   (physics modes 4 and 5) goes into it without the entry animation. */
// @retail 0xeccc0
bool __stdcall unit_action_set_perch_pose(long unit_index, s_unit_request *request)
{
	bool result = false;
	long state_name;

	switch (*(short *)((byte *)request + 4))
	{
	case 0:
		state_name = 0xf000545;
		break;
	case 1:
		state_name = 0x10000546;
		break;
	case 2:
		state_name = 0x11000555;
		break;
	case 3:
		state_name = 0x12000547;
		break;
	default:
		goto done;
	}

	long state = *((byte *)UNIT_ACTION_UNIT_GET(unit_index) + 0x3dc);
	long action_name = state == 5 || state == 4 ? 0x400000c : 0x5000049;

	result = unit_action_start_positioned_pose(unit_index, state_name, 5, action_name, (point3f const *)((byte *)request + 8),
		(vector3f const *)((byte *)request + 0x14));
done:
	return result;
}

/* Leaves a pose in order to leap to the point at +4 of the request (type 46). */
// @retail 0xecd50
bool __stdcall unit_action_leap_from_pose(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (unit_action_exit_pose(unit_index, request))
	{
		s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));

		actions->active[1] |= 0x4000;
		actions->leap_target = *(vector3f *)((byte *)request + 4);
		result = true;
	}
	return result;
}

bool projectile_solve_ballistic_arc(real speed, real gravity_scale, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time_out, real *distance, real *vertical_speed, real *horizontal_speed);
void object_store_velocities(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity,
	bool unknown);
void havok_object_set_velocity(long object_index, void *a, void *b, bool c);

/* Leaps to the point kept by unit_action_leap_from_pose. The first arc only gives the lowest speed that
   reaches it; the leap is made with 0.01 more. */
// @retail 0xecdc0
void __stdcall unit_action_leap_on_exit(long unit_index, long type)
{
	unit_action_restore_after_pose(unit_index, 0x6000086, 0x400000c);

	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	point3f center;
	real launch_speed;
	real speed;
	vector3f velocity;

	object_get_world_position(unit_index, &center);
	projectile_solve_ballistic_arc(1.0f, 1.0f, &center, (point3f const *)&actions->leap_target, &launch_speed, NULL, NULL,
		false, &velocity, &speed, NULL, NULL, NULL, NULL);
	launch_speed += 0.01f;
	if (projectile_solve_ballistic_arc(launch_speed, 1.0f, &center, (point3f const *)&actions->leap_target,
		NULL, NULL, NULL, false, &velocity, &speed, NULL, NULL, NULL, NULL))
	{
		vector3f_scale(&velocity, speed, &velocity);
		object_store_velocities(unit_index, &velocity, NULL, false);
		havok_object_set_velocity(unit_index, &velocity, NULL, 1);
		if (length_sq3f(&velocity) > 0.0001f)
		{
			object_set_physics_at_rest(unit_index, false);
			object_wake_with_parents(unit_index);
			object_request_late_update(unit_index);
		}
	}
}

/* Plays the animation that prepares a jump (type 48), not for a biped in the air. If the byte at +4 of the
   request is set, the unit turns to the direction at +8. */
// @retail 0xecf30
bool __stdcall unit_action_prepare_jump(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (!unit_animation_blocks_new_action(unit_index) &&
		(UNIT_ACTION_UNIT_GET(unit_index)->object_type != 0 || !biped_is_airborne(unit_index)) &&
		unit_animation_base_change(unit_index, 0x7000101, 0x7000101, 0x7000101, 0xa00003e, 0.1f, 0, 0))
	{
		if (*((bool *)request + 4))
			unit_action_set_horizontal_facing(unit_index, (point2f const *)((byte *)request + 8));
		result = true;
	}
	return result;
}

bool __stdcall biped_apply_takeoff_velocity(long unit_index);

// Makes a biped jump when the animation that prepares it has ended.
// @retail 0xecfc0
void __stdcall unit_action_jump_preparation_finished(long unit_index, long type)
{
	if (UNIT_ACTION_UNIT_GET(unit_index)->object_type == 0)
		biped_apply_takeoff_velocity(unit_index);
}

void quaternion_product(quaternionf const *a, quaternionf const *b, quaternionf *out);
extern vector3f *g_real_math_left3d;
PRIVATE __forceinline point3f *unit_action_transform_point(transform4x3f const *matrix, point3f const *point, point3f *out);
PRIVATE __forceinline point3f *unit_action_untransform_point(transform4x3f const *matrix, point3f const *point, point3f *out);

/* the inline form of matrix4x3_from_position_and_axes */
PRIVATE __forceinline void unit_action_frame_build(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up)
{
	out->scale = 1.f;
	out->forward = *forward;
	cross3f(up, forward, &out->left);
	out->up = *up;
	out->position = *position;
}

/* a point that is scaled already, moved from a matrix's frame into the world */
PRIVATE __forceinline point3f *unit_action_point_to_world(transform4x3f const *matrix, real x, real y, real z, point3f *out)
{
	out->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	out->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
	return out;
}

/* Holds a unit in one of two animations for a time (type 49). actor_initialize_parent requests this after
   revival. Offset +6 selects the marker and animation. The duration at +4 defaults to two seconds for
   nonpositive tick counts. The root correction keeps the body in place as the unit turns. */
// @retail 0xecff0
bool __stdcall unit_action_ledge_hoist(long unit_index, s_unit_request *request)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	transform4x3f object_matrix;
	s_object_marker marker;
	bool result = false;

	object_compute_world_transform(unit_index, &object_matrix);
	if (unit->object_type == 0)
		character_physics_set_mode((byte *)UNIT_ACTION_UNIT_GET(unit_index) + 0x3dc, 1);

	switch (*(short *)((byte *)request + 6))
	{
	case 0:
		result = object_find_markers(unit_index, 0xf0005b4, &marker, 1, false) > 0 &&
			unit_animation_base_change(unit_index, 0x6000086, 0x7000101, 0x7000101, 0xc0005b7, 0.1f, 0, 0);
		break;
	case 1:
		result = object_find_markers(unit_index, 0xe0005b5, &marker, 1, false) > 0 &&
			unit_animation_base_change(unit_index, 0x6000086, 0x7000101, 0x7000101, 0xb0005b8, 0.1f, 0, 0);
		break;
	}
	if (result)
	{
		vector3f forward;
		vector3f up;

		if (unit->parent_object_index == NONE)
		{
			vector3f left;

			vector3f_scale(&marker.matrix.up, -1.0f, &forward);
			up = object_matrix.up;
			cross3f(&up, &forward, &left);
			if (0.0f >= vector3f_normalize_get_length(&left))
			{
				up = *g_real_math_up3d;
				left = *g_real_math_left3d;
			}
			cross3f(&left, &up, &forward);
			object_set_position_and_axes(unit_index, NULL, &forward, &up, NULL, false);
		}

		byte *seat_transform = (byte *)unit + *(short *)((byte *)unit + 0x10e);
		transform4x3f frame;
		point3f world;
		point3f local;
		quaternionf object_orientation;
		quaternionf inverse_rotation;
		quaternionf orientation;

		/* The unit turns against the marker's up axis. For an attached unit the original uses
		   forward and up here without setting them. */
		unit_action_frame_build(&frame, &object_matrix.position, &forward, &up);
		real scale = object_matrix.scale;
		real x = ((point3f *)(seat_transform + 0x10))->x;
		real z = ((point3f *)(seat_transform + 0x10))->z;
		real y = ((point3f *)(seat_transform + 0x10))->y;

		if (scale != 1.0f)
		{
			x *= scale;
			y *= scale;
			z *= scale;
		}
		unit_action_point_to_world(&object_matrix, x, y, z, &world);
		unit_action_untransform_point(&frame, &world, &local);
		quaternion_from_matrix3x3(&object_matrix.rotation, &object_orientation);
		quaternion_from_matrix3x3(&frame.rotation, &inverse_rotation);
		inverse_rotation.w *= -1.0f;
		quaternion_product(&object_orientation, (quaternionf const *)seat_transform, &orientation);
		quaternion_product(&inverse_rotation, &orientation, &orientation);
		*(point3f *)(seat_transform + 0x10) = local;
		*(quaternionf *)seat_transform = orientation;

		actions->hoist_ticks = *(short *)((byte *)request + 4);
		if (actions->hoist_ticks <= 0)
			actions->hoist_ticks = g_game_time_globals->ticks_per_second << 1;
		actions->active[1] |= 0x20000;
	}
	return result;
}

/* Counts down while either hold animation plays. At zero, starts 0xf00003a and ends the action. Replacing
   the hold animation early ends the action without that transition. */
// @retail 0xed560
bool __stdcall unit_action_ledge_hoist_update(long unit_index, long type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	bool result = false;
	long state_name;
	long action_name;

	unit_animation_get_current_names(unit_index, &action_name, &state_name);
	if ((state_name == 0xc0005b7 || state_name == 0xb0005b8) && actions->hoist_ticks > 0)
	{
		if (--actions->hoist_ticks > 0)
			result = true;
		else
			unit_animation_base_change(unit_index, 0x6000086, 0x7000101, 0x7000101, 0xf00003a, 0.1f, 0, 0);
	}
	return result;
}

/* Plays the animation with which a vehicle lets out a squad member, and sets the ticks until that one
   appears: at the animation's event, or after three seconds if it has none. */
// @retail 0xed600
bool unit_action_play_spawn_animation(long unit_index, s_unit_actions *actions)
{
	bool result = false;
	c_animation_channel *channel = NULL;

	if (unit_animation_play_name(unit_index, 0x800061e, 0.0f, &channel, 0))
	{
		real event_time = channel->get_event_time();

		if (event_time >= 0.0f)
			actions->surprise_ticks = (short)unit_action_round_long((real)g_game_time_globals->ticks_per_second * event_time);
		else
			actions->surprise_ticks = g_game_time_globals->ticks_per_second * 3;
		result = true;
	}
	return result;
}

/* Starts to let a member of a squad out of a vehicle (type 50, from squad_spawn): the squad is at +4 of the
   request, its placement at +6. A closed vehicle (0x700005d) opens first. */
// @retail 0xed680
bool __stdcall unit_action_begin_squad_spawn(long unit_index, s_unit_request *request)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	long state_name;
	long action_name;
	bool result;

	actions->surprise_value = *(short *)((byte *)request + 4);
	actions->surprise_type = *(word *)((byte *)request + 6);
	actions->surprise_ticks = NONE;
	unit_animation_get_current_names(unit_index, &action_name, &state_name);
	if (state_name == 0x700005d)
		result = unit_action_play_animation_tree(unit_index, 0x700005c);
	else
		result = unit_action_play_spawn_animation(unit_index, actions);
	if (result)
		actions->active[1] |= 0x40000;
	return result;
}

void squad_spawn(short value, long type, short a, bool b, bool c);

/* Waits until the vehicle is open, plays the spawn animation, and when its time is up spawns the squad
   member, unless bit 2 at +0x10a says that the vehicle's body is used up. */
// @retail 0xed710
bool __stdcall unit_action_squad_spawn_update(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	s_animation_state *state = (s_animation_state *)((byte *)unit + unit->animation_state_offset);
	long state_name;
	long action_name;
	bool result = true;

	unit_animation_get_current_names(unit_index, &action_name, &state_name);
	if (state_name != 0x700005c || (*((byte *)state + 0x6c) & 1) || !TEST_FIELD_BIT(state->channels[0].is_playing) ||
		(state->channels[0].status_flags & 1) || (state->channels[0].status_flags & 8))
	{
		if (state_name != 0x800061e && actions->surprise_ticks <= 0)
		{
			result = unit_action_play_spawn_animation(unit_index, actions);
		}
		else if (actions->surprise_ticks > 0 && --actions->surprise_ticks <= 0)
		{
			if (!TEST_FIELD_BIT((unit->vitality_state_flags >> 2) & 1))
				squad_spawn(1, actions->surprise_value, actions->surprise_type, 1, 0);
			actions->surprise_value = NONE;
			actions->surprise_type = NONE;
			result = false;
		}
	}
	return result;
}

/* Schedules a weapon check for the flinch event (type 51), or one third of the way through the animation if
   it has no event. If neither animation starts, the check runs on the next update. */
// @retail 0xed800
bool __stdcall unit_action_start_flinch(long unit_index, s_unit_request *request)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);

	actions->flinch_ticks = 0;
	if (unit_animation_base_change(unit_index, 0x700002c, 0x7000101, 0x7000101, 0x700002c, 0.2f, 0, 0) ||
		unit_animation_base_change(unit_index, 0x6000086, 0x7000101, 0x7000101, 0x700002c, 0.2f, 0, 0))
	{
		s_animation_state *state = (s_animation_state *)((byte *)unit + unit->animation_state_offset);
		real event_time = state->channels[0].get_event_time();

		if (event_time >= 0.0f)
		{
			actions->flinch_ticks = (short)unit_action_round_long((real)g_game_time_globals->ticks_per_second * event_time);
		}
		else
		{
			real fallback_time = state->channels[0].get_duration() * 0.33333334f;
			actions->flinch_ticks = (short)unit_action_round_long((real)g_game_time_globals->ticks_per_second * fallback_time);
		}
	}
	actions->active[1] |= 0x80000;
	return true;
}

void *actor_get_character_melee_settings(long actor_index);

/* Leaves an empty hand or melee weapon alone. Otherwise tries to create the replacement in the actor's
   melee settings at +0x3c. If none is specified or creation fails, the unit drops its primary weapon. */
// @retail 0xed910
bool __stdcall unit_action_resolve_weapon_loss(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	s_record_pool *objects = g_object_headers;
	bool result = true;

	if (--actions->flinch_ticks <= 0)
	{
		long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), 0);

		if (weapon_index != NONE &&
			!(g_tag_instances[((s_unit_action_header *)objects->data)[weapon_index & 0xffff].unit->definition_index & 0xffff].bytes[0x12f] & 1))
		{
			long actor_index = unit->actor_index;

			if (actor_index != NONE)
			{
				byte *actor_definition = (byte *)actor_get_character_melee_settings(actor_index);

				if (actor_definition && *(long *)(actor_definition + 0x3c) != NONE)
				{
					s_unit_action_object_placement data;

					object_placement_set_defaults(&data, *(long *)(actor_definition + 0x3c), unit_index, NULL);

					long new_weapon_index = object_new_from_placement(&data);

					if (new_weapon_index != NONE)
					{
						unit_give_weapon(unit_index, new_weapon_index, 4);
						return false;
					}
				}
			}

			s_unit_request drop;

			drop.type = 9;
			*((bool *)&drop + 4) = true;
			unit_action_drop_weapon(unit_index, &drop);
		}
		result = false;
	}
	return result;
}

/* Plays the melee flurry (type 52), which actors use to taunt. Its event damages what is around the unit. */
// @retail 0xeda30
bool __stdcall unit_action_melee_flurry(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (unit_animation_base_change(unit_index, 0x6000086, 0x7000101, 0x7000101, 0xc0006b3, 0.2f, 0, 0))
		result = true;
	return result;
}

/* the result of collision_trace_line (the fields read here) */
struct s_collision_test_result
{
	long type;
	real t;
	point3f point;
	byte unknown14[0x24 - 0x14];
	short surface_type_index;
	byte unknown26[0x5c - 0x26];
};

bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);
void actor_behavior_record_deployed_weapon(long actor_index, long value);
extern vector3f *g_real_math_forward3d;

/* Drops the carried weapon and creates its deployed form (definition offset +0x2f4). A probe from 0.2 above
   the marker to 0.8 below finds the ground. Without a hit or marker, placement uses the unit's height. Only
   a successful deployment for an actor records the new object and deletes the old weapon. */
// @retail 0xeda70
void __stdcall unit_action_place_deployed_weapon(long unit_index)
{
	s_record_pool *objects = g_object_headers;
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	long weapon_index = unit_action_hand_weapon_get(unit, 0);

	if (weapon_index != NONE)
	{
		byte *s_equipped_weapon_tag = g_tag_instances[((s_unit_action_header *)objects->data)[weapon_index & 0xffff].unit->definition_index & 0xffff].bytes;

		if (*(long *)(s_equipped_weapon_tag + 0x2f4) != NONE)
		{
			s_object_marker marker;
			point3f position;
			point3f center;
			vector3f forward;
			vector3f up;

			if (object_find_markers(weapon_index, 0xc0006ad, &marker, 1, false) > 0)
			{
				point3f start;
				vector3f probe;
				s_collision_test_result collision;

				collision.surface_type_index = NONE;
				position = marker.matrix.position;
				forward = marker.matrix.forward;
				up = marker.matrix.up;
				start.x = g_real_math_up3d->i * 0.2f + position.x;
				start.y = g_real_math_up3d->j * 0.2f + position.y;
				start.z = g_real_math_up3d->k * 0.2f + position.z;
				probe.i = g_real_math_up3d->i * -1.0f;
				probe.j = g_real_math_up3d->j * -1.0f;
				probe.k = g_real_math_up3d->k * -1.0f;
				if (collision_trace_line(0x84000d, &start, &probe, NONE, NONE, &collision))
				{
					position = collision.point;
					up = *g_real_math_up3d;
					forward.k = 0.0f;
					if (vector3f_normalize_get_length(&forward) == 0.0f)
						forward = *g_real_math_forward3d;
				}
				else
				{
					object_get_world_position(unit_index, &center);
					object_get_facing_in_world(unit_index, &forward, &up);
					position = marker.matrix.position;
					position.z = center.z;
				}
			}
			else
			{
				object_get_world_position(weapon_index, &position);
				object_get_world_position(unit_index, &center);
				object_get_facing_in_world(unit_index, &forward, &up);
				position.z = center.z;
			}

			s_unit_request drop;

			drop.type = 9;
			*((bool *)&drop + 4) = true;
			if (unit_action_drop_weapon(unit_index, &drop))
			{
				s_unit_action_unit *current = UNIT_ACTION_UNIT_GET(unit_index);
				s_unit_action_object_placement data;

				object_placement_set_defaults(&data, *(long *)(s_equipped_weapon_tag + 0x2f4), NONE, NULL);
				data.position = position;
				data.forward = forward;
				data.up = up;

				long deployed_index = object_new_from_placement(&data);

				if (deployed_index != NONE && current->actor_index != NONE)
				{
					s_unit_request pause;

					pause.type = 0x17;
					*((bool *)&pause + 4) = false;
#if GAME_BUILD
					/* The original leaves the second flag unset. If it happens to be 1, the animations of the
					   deployed weapon stay paused; the other senders of this request give false. */
					*((bool *)&pause + 5) = false;
#endif
					unit_action_play_rise(deployed_index, &pause);
					actor_behavior_record_deployed_weapon(current->actor_index, deployed_index);
					object_request_deletion(weapon_index);
				}
			}
		}
	}
	actions->weapon_planted = true;
}

real normalize2d(point2f *v);

/* Starts to deploy the unit's weapon (type 53). If the byte at +4 of the request is set, the unit turns to
   the direction at +8. */
// @retail 0xede60
bool __stdcall unit_action_plant_weapon(long unit_index, s_unit_request *request)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	bool result = false;

	if (unit_animation_base_change(unit_index, 0x6000086, 0x7000101, 0x7000101, 0x60006ac, 0.2f, 0, 0))
	{
		actions->active[1] |= 0x200000;
		actions->weapon_planted = false;
		if (*((bool *)request + 4))
		{
			point2f facing = *(point2f *)((byte *)request + 8);

			if (normalize2d(&facing) > 0.0f)
				unit_action_set_horizontal_facing(unit_index, &facing);
		}
		result = true;
	}
	return result;
}

/* Sets the weapon up at the event of the animation. The action also ends if another animation replaces it. */
// @retail 0xedf10
bool __stdcall unit_action_plant_weapon_update(long unit_index, long type)
{
	bool done = false;
	long state_name;
	long action_name;

	unit_animation_get_current_names(unit_index, &action_name, &state_name);
	if (state_name != 0x60006ac)
	{
		done = true;
	}
	else
	{
		switch (unit_animation_get_event_phase(unit_index, true))
		{
		case 1:
			unit_action_place_deployed_weapon(unit_index);
			done = true;
			break;
		}
	}
	return !done;
}

// Sets the weapon up at the end of the animation if its event has not done so.
// @retail 0xedf60
void __stdcall unit_action_plant_weapon_finished(long unit_index, long type)
{
	if (!UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index))->weapon_planted)
		unit_action_place_deployed_weapon(unit_index);
}

/* Stands a unit upright and turns it to a horizontal direction, unless it is attached to another object. */
// @retail 0xedfa0
void unit_action_set_horizontal_facing(long unit_index, point2f const *facing)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	if (unit->parent_object_index == NONE)
	{
		vector3f_assign(&unit->forward, facing->x, facing->y, 0.0f);
		unit->up = *g_real_math_up3d;
	}
}

/* Stands a unit upright and turns it to where it aims. */
// @retail 0xedff0
void unit_action_face_aim(long unit_index)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	point2f facing = *(point2f const *)&unit->aim_direction;

	if (planar_normalize(&facing) > 0.0f)
		unit_action_set_horizontal_facing(unit_index, &facing);
}

void object_physics_remove_from_world(long unit_index);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);
void __stdcall biped_begin_animated_pose(long unit_index, point3f const *point);
void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward,
	vector3f const *up);

/* These inline forms of transform4x3f_apply_point and matrix4x3_unapply_point convert between local and
   world coordinates. At zero scale the forward transform returns the frame origin and the inverse returns
   the zero point. */
PRIVATE __forceinline point3f *unit_action_transform_point(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;

	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	out->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
	return out;
}

PRIVATE __forceinline point3f *unit_action_untransform_point(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	if (matrix->scale != 0.0f)
	{
		real x = point->x - matrix->position.x;
		real y = point->y - matrix->position.y;
		real z = point->z - matrix->position.z;

		if (matrix->scale != 1.0f)
		{
			real inverse = 1.0f / matrix->scale;

			x = inverse * x;
			y = inverse * y;
			z = inverse * z;
		}
		out->x = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
		out->y = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
		out->z = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
	}
	else
	{
		out->x = 0.0f;
		out->y = 0.0f;
		out->z = 0.0f;
	}
	return out;
}

/* Starts action_name in mode state_name, falling back to idle in that mode. A biped enters physics mode 4
   with its root adjusted to preserve the body's starting pose. Other units move directly to the point and
   leave the physics world if present. */
// @retail 0xee090
bool __stdcall unit_action_start_positioned_pose(long unit_index, long state_name, long mode, long action_name, point3f const *point,
	vector3f const *facing)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	bool result = unit_animation_base_change(unit_index, state_name, 0x7000101, 0x7000101, action_name, 0.1f, 0, 0);

	if (!result)
	{
		result = unit_animation_base_change(unit_index, state_name, 0x7000101, 0x7000101, 0x400000c, 0.1f, 0, 0);
	}
	if (result)
	{
		object_detach_by_type(unit_index);
		if (unit->object_type != 0)
		{
			if (TEST_FIELD_BIT((unit->havok_state_flags >> 6) & 1))
			{
				object_physics_remove_from_world(unit_index);
				object_change_velocities_and_wake(unit_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
			}
			object_set_position_and_axes(unit_index, point, facing, g_real_math_up3d, NULL, false);
		}
		else
		{
			vector3f flat;
			transform4x3f object_matrix;
			transform4x3f target;
			point3f local;
			quaternionf object_orientation;
			quaternionf target_orientation;
			quaternionf orientation;

			flat = *facing;
			flat.k = 0.0f;
			object_compute_world_transform(unit_index, &object_matrix);
			biped_begin_animated_pose(unit_index, point);
			if (vector3f_normalize_get_length(&flat) > 0.0f)
				object_set_position_and_axes(unit_index, NULL, &flat, g_real_math_up3d, NULL, false);

			byte *seat_transform = (byte *)unit + *(short *)((byte *)unit + 0x10e);
			point3f world;

			matrix4x3_from_position_and_axes(&target, point, facing, g_real_math_up3d);
			unit_action_transform_point(&object_matrix, (point3f *)(seat_transform + 0x10), &world);
			unit_action_untransform_point(&target, &world, &local);
			quaternion_from_matrix3x3(&object_matrix.rotation, &object_orientation);
			quaternion_from_matrix3x3(&target.rotation, &target_orientation);
			target_orientation.w *= -1.0f;
			quaternion_product(&object_orientation, (quaternionf const *)seat_transform, &orientation);
			quaternion_product(&target_orientation, &orientation, &orientation);
			*(point3f *)(seat_transform + 0x10) = local;
			*(quaternionf *)seat_transform = orientation;
		}
		actions->pose_mode = (short)mode;
	}
	return result;
}

/* Places the unit upright at the root node's horizontal position and subtracts the default root height. The
   model's inverse root transform gives the facing. Unless either name is NONE, starts the requested
   animation before restoring the default root position and orientation. */
// @retail 0xee460
bool __stdcall unit_action_align_to_root(long unit_index, long state_name, long action_name)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	byte *definition = g_tag_instances[UNIT_ACTION_UNIT_GET(unit_index)->definition_index & 0xffff].bytes;
	byte *model = g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes;
	byte *graph = g_tag_instances[*(long *)(model + 4) & 0xffff].bytes;
	byte *root = *(byte **)(graph + 0x4c);
	transform4x3f root_matrix = *(transform4x3f *)(root + 0x28);
	point3f root_position = *(point3f *)(root + 0xc);
	quaternionf root_orientation = *(quaternionf *)(root + 0x18);
	s_unit_action_unit *current = UNIT_ACTION_UNIT_GET(unit_index);
	transform4x3f const *nodes = (transform4x3f const *)((byte *)current + *(short *)((byte *)current + 0x116));
	point3f position = nodes->position;
	transform4x3f matrix;
	vector3f forward;

	position.z = position.z - root_position.z;
	matrix4x3_concatenate(nodes, &root_matrix, &matrix);
	forward = matrix.forward;
	forward.n[2] = 0.0f;
	if (normalize3d(&forward) == 0.0f)
		forward = *g_real_math_forward3d;
	object_set_position_and_axes(unit_index, &position, &forward, g_real_math_up3d, NULL, false);
	if (state_name != NONE && action_name != NONE)
		unit_animation_base_change(unit_index, state_name, 0x7000101, 0x7000101, action_name, 0.0f, 0, 2);

	byte *seat_transform = (byte *)unit + *(short *)((byte *)unit + 0x10e);

	*(point3f *)(seat_transform + 0x10) = root_position;
	*(quaternionf *)seat_transform = root_orientation;
	object_refresh_nodes_and_bounds(unit_index);
	return true;
}

void first_person_weapon_play_state(long user_index, long weapon_index, long equipped_slot_index, long state);

/* Puts a user's first person weapon in a state. Overheating (14) and recovering (15) also go to the unit as
   requests, and a shot, fired or failed (states 1 to 4), sets 0.3 seconds of the fire blend for that hand. */
// @retail 0xee680
void first_person_weapon_apply_state(long user_index, long state, long secondary, long weapon_index)
{
	if (local_player_exists(user_index))
	{
		long player_index = g_local_player_assignments->entries[user_index];

		long unit_index = *(long *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x2c);

		if (unit_index != NONE)
		{
			switch (state)
			{
			case 14:
			{
				long request_type;
				if (secondary)
					request_type = 0x39;
				else
					request_type = 0x36;
				unit_request_by_type(unit_index, request_type);
				break;
			}
			case 15:
			{
				long request_type;
				if (secondary)
					request_type = 0x3b;
				else
					request_type = 0x38;
				unit_request_by_type(unit_index, request_type);
				break;
			}
			case 1:
			case 2:
			case 3:
			case 4:
			{
				byte *unit = (byte *)UNIT_ACTION_UNIT_GET(unit_index);

				if (!secondary)
					unit[0x1fa] = unit_action_round((real)g_game_time_globals->ticks_per_second * 0.3f);
				else
					unit[0x1fb] = unit_action_round((real)g_game_time_globals->ticks_per_second * 0.3f);
				break;
			}
			}
		}
	}
	first_person_weapon_play_state(user_index, weapon_index, secondary, state);
}

/* Shows a state of the weapon in a unit's hand: in the first person view of its local user, or on the weapon
   itself if there is none. The states 0x13, 0x15 and 0x19 are for the second hand. */
// @retail 0xee7f0
void unit_set_first_person_state(long unit_index, long state)
{
	long user_index;

	if (unit_get_player_index(unit_index) == NONE)
		user_index = NONE;
	else
		user_index = unit_action_player_value28_get(unit_get_player_index(unit_index));

	long secondary;

	switch (state)
	{
	case 0x13:
	case 0x15:
	case 0x19:
		secondary = true;
		break;
	default:
		secondary = false;
		break;
	}

	first_person_weapon_play_state(user_index, unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), secondary),
		secondary, state);
}

void __stdcall weapon_clear_triggers_and_magazines(long object_index);
long weapon_play_effect(long object_index, long tag_index, long effect_index, real scale_a, real scale_b);
short first_person_weapon_animation_ticks(long weapon_index, long animation_name, short type);
bool weapon_change_state_and_animation(long weapon_index, long state, bool force);

// Starts to draw a weapon. silent leaves out the effect. Unless immediate is set, the weapon is blocked
// until its draw animation is done, and the delay at +0x138 of its definition (in seconds) starts.
// @retail 0xfff40
void __stdcall weapon_begin_draw(long weapon_index, bool silent, bool immediate)
{
    byte *object = *(byte **)(g_object_headers->data + (weapon_index & 0xffff) * 12 + 8);
    byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
    weapon_clear_triggers_and_magazines(weapon_index);
    weapon_change_state_and_animation(weapon_index, 9, true);
    if (!silent) weapon_play_effect(weapon_index, *(long *)(definition + 0x144), NONE, 0.0f, 0.0f);
    if (immediate)
        *(short *)(object + 0x17c) = 0;
    else
    {
        *(word *)(object + 0x16c) &= ~0x20;
        *(short *)(object + 0x19e) = (short)unit_action_round_long((real)*(short *)((byte *)g_game_time_globals + 2) * *(real *)(definition + 0x138));
        *(short *)(object + 0x17c) = first_person_weapon_animation_ticks(weapon_index, 0x05000024, 1);
    }
}

