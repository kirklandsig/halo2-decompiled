// @flags /O2 /arch:SSE /Gr
/* What a unit does when it gets a request: the handlers of the request types in
   g_unit_request_definition_table (src/unit_request_dispatch.cpp). They reload, switch, drop and trade
   weapons, throw grenades, strike in melee, get in and out of vehicles, and make bipeds climb, take cover,
   fly and leap. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "object_placement_data.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "weapon_definition.h"
#include "player_datum.h"
#include "unit_record.h"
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

#include "record_pool.h"
#include "unit_request_dispatch.h"
#include "unit_action_status.h"
#include "simulation_entity_create.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "unit_seat_entry_animation.h"
#include "unit_object_type.h"
#include "unit_animation_access.h"
#include "unit_animation_layers.h"
#include "unit_animation_control.h"
#include "unit_weapon_queries.h"
#include "weapons.h"
#include "unit_weapon_zoom.h"
#include "weapon_magazine_busy.h"
#include "unit_actions.h"
#include "simulation_objects.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "vector_angle_and_perpendicular.h"
#include "render_light_setup.h"
#include "unit_eye_position.h"
#include "simulation_event_senders.h"
#include "object_deletion.h"
#include "actor_targeting.h"
#include "moving_platform_velocity.h"
#include "projectiles.h"
#include "player_lifecycle.h"
#include "new_hud_warning_pulses.h"
#include "game_time_conversion.h"
#include "items.h"
#include "unit_dual_wielding.h"
#include "object_queries.h"
#include "hud_prompts_and_item_messages.h"
#include "ai_weapon_trade.h"
#include "biped_airborne.h"
#include "first_person_users.h"
#include "bipeds.h"
#include "biped_physics_reset.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "game_engine_shared_rules.h"
#include "actor_behavior_vehicle_enter.h"
#include "ai_vehicle_events.h"
#include "player_control_view.h"
#include "biped_interactions.h"
#include "damage.h"
#include "game_allegiances.h"
#include "vehicle_overturn_test.h"
#include "havok_component_main_body.h"
#include "physics_model_shapes.h"
#include "material_impact_response.h"
#include "havok_bsp_surface_shapes.h"
#include "vector_basis_and_quaternion.h"
#include "character_motion_and_contacts.h"
#include "game_havok_world.h"
#include "squad_management.h"
#include "collision_queries.h"
#include "view_projection_and_weather.h"
#include "object_velocity_change.h"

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
	short revival_hold_ticks;
	vector3f leap_target;
	long melee_name;
	byte melee_flags;
	char melee_damage_scale; /* read unsigned, 0xff for the full scale */
	char melee_counter; /* since the attack began */
	char melee_damage_ticks; /* when the blow falls, or NONE */
	char melee_end_ticks; /* when the next attack may start, or NONE */
	char melee_ticks; /* when the attack is over */
	short pose_mode; /* 0 none, 1 climb, 2 vault, 3 takeoff, 4 landing, 5 perch, 6 cover, 7 peek from cover */
	short squad_spawn_ticks; /* until a squad member comes out of the vehicle */
	short squad_index; /* the squad */
	short squad_placement_index; /* the squad's placement */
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
		struct { char current_weapon_index; char secondary_weapon_index; };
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

#define UNIT_ACTION_UNIT_GET(index) (((s_unit_action_header *)g_object_headers->data)[(index) & 0xffff].unit)
#define UNIT_ACTION_HEADER_GET(index) (&((s_unit_action_header *)g_object_headers->data)[(index) & 0xffff])
#define UNIT_ACTIONS_GET(unit) ((s_unit_actions *)((byte *)(unit) + (unit)->actions_offset))
#define UNIT_ACTION_ANIMATION_STATE_GET(unit) \
	((s_unit_action_animation_state *)((byte *)(unit) + (unit)->animation_state_offset))
#define UNIT_ACTION_ACTIVE(actions, type) (((actions)->active[(type) >> 5] >> ((type) & 0x1f)) & 1)

void __stdcall unit_action_restore_after_pose(long unit_index, long state_name, long action_name);

/* the weapon in a unit's first or second hand, or NONE */
PRIVATE inline long unit_action_weapon_get(s_unit_action_unit *unit, bool secondary)
{
	char index = secondary ? unit->secondary_weapon_index : unit->current_weapon_index;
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
		case _animation_landing_attack:
			unit_cause_area_damage(unit_index, 1);
			break;
		case _animation_melee_flurry:
			unit_cause_area_damage(unit_index, 2);
			break;
		case _animation_melee:
		case _animation_melee_rising:
		case _animation_melee_variant_1:
		case _animation_lunge_strike:
		case _animation_melee_first:
		case _animation_melee_second:
		case _animation_melee_third:
		case _animation_melee_variant_3:
		case _animation_melee_airborne:
		case _animation_melee_variant_2:
		case _animation_melee_after_first:
		case _animation_melee_after_second:
		case _animation_airborne_lunge_strike:
			if (TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index)), _unit_request_melee)))
			{
				unit_cause_area_damage(unit_index, 0);
				if (!(keep & 1))
					unit_action_finish(unit_index, _unit_request_melee);
			}
			break;
		}
	}
}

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
	long next_state = _string_id_current;
	long next_action = _string_id_current;

	if (state_name)
		next_state = *state_name;
	if (action_name)
		next_action = *action_name;

	if (unit_animation_is_seat_entry(unit_index))
	{
		long current = UNIT_ACTION_ANIMATION_STATE_GET(unit)->state_name;

		if (current == _animation_cover_1 || current == _animation_cover_2 || current == _animation_cover_3)
		{
			unit_action_finish(unit_index, _unit_request_take_cover);
			next_state = _string_id_current;
			next_action = _animation_idle;
		}
		else if (current == _animation_vault)
		{
			unit_action_finish(unit_index, _unit_request_vault_obstacle);
			next_action = _animation_airborne;
			next_state = _animation_mode_default;
		}
		else if (current == _animation_climb)
		{
			unit_action_finish(unit_index, _unit_request_climb_obstacle);
			next_action = _animation_idle;
			next_state = _animation_mode_default;
		}
		else if (current == _animation_perch_0 || current == _animation_perch_1 || current == _animation_perch_2 || current == _animation_perch_3)
		{
			unit_action_finish(unit_index, _unit_request_perch_pose);
			next_state = _string_id_current;
			next_action = _animation_idle;
		}
		else
		{
			unit_action_finish(unit_index, _unit_request_vehicle_entry);
		}
	}
	else
	{
		switch (name)
		{
		case _animation_land:
			unit_action_finish(unit_index, _unit_request_land);
			next_state = _animation_mode_default;
			next_action = _animation_idle;
			break;
		case _animation_exit:
		{
			if (unit_action_get_pose_mode(unit_index).value != _unit_pose_none)
			{
				if (TEST_FIELD_BIT((actions->active[1] >> (_unit_request_resume_flight - 32)) & 1))
				{
					unit_action_finish(unit_index, _unit_request_resume_flight);
					next_state = _animation_mode_flying;
					next_action = _animation_idle;
				}
				else if (TEST_FIELD_BIT((actions->active[1] >> (_unit_request_leap_from_pose - 32)) & 1))
				{
					unit_action_finish(unit_index, _unit_request_leap_from_pose);
					next_state = _animation_mode_default;
					next_action = _animation_idle;
				}
				else
				{
					unit_action_finish(unit_index, _unit_request_exit_pose);
					next_state = _animation_mode_default;
					next_action = _animation_airborne;
				}
			}
			else
			{
				unit_action_finish(unit_index, _unit_request_vehicle_exit);
				next_state = _animation_mode_default;
				next_action = _animation_airborne;
			}
			break;
		}
		case _animation_board:
			unit_action_finish(unit_index, _unit_request_vehicle_board);
			break;
		case _animation_enter_vertical:
			unit_action_finish(unit_index, _unit_request_enter_vertical);
			next_state = _animation_mode_vertical;
			next_action = _animation_idle;
			break;
		case _animation_exit_vertical:
			unit_action_finish(unit_index, _unit_request_exit_vertical);
			next_state = _animation_mode_default;
			next_action = _animation_airborne;
			break;
		case _animation_plant_weapon:
			unit_action_finish(unit_index, _unit_request_plant_weapon);
			next_state = _animation_mode_default;
			next_action = _animation_idle;
			break;
		case _animation_takeoff:
			unit_action_finish(unit_index, _unit_request_takeoff);
			next_state = _animation_mode_flying;
			next_action = _animation_idle;
			break;
		case _animation_put_away:
			unit_action_finish(unit_index, _unit_request_weapon_switch);
			break;
		case _animation_eject:
			unit_action_finish(unit_index, _unit_request_vehicle_ejection);
			break;
		case _animation_squad_spawn:
			next_action = _animation_idle;
			next_state = _string_id_current;
			break;
		case _animation_prepare_jump:
			unit_action_finish(unit_index, _unit_request_prepare_jump);
			next_action = _animation_rising;
			break;
		case _animation_overheated:
			unit_request_by_type(unit_index, _unit_request_overheated);
			break;
		case _animation_overheat:
			unit_request_by_type(unit_index, _unit_request_overheated);
			break;
		case _animation_offhand_put_away:
			unit_action_finish(unit_index, _unit_request_offhand_weapon_switch);
			break;
		case _animation_revival_end_alternate:
		case _animation_revival_release:
			unit_action_finish(unit_index, _unit_request_revival_hold);
			next_action = _animation_idle;
			next_state = _animation_mode_default;
			break;
		case _animation_offhand_overheated:
			unit_request_by_type(unit_index, _unit_request_offhand_overheated);
			break;
		case _animation_offhand_overheat:
			unit_request_by_type(unit_index, _unit_request_offhand_overheated);
			break;
		}
	}

	/* a weapon of reload style 3 plays the overheated animation after a shot of its second barrel */
	if (name == _animation_fire_1)
	{
		s_record_pool *objects = g_object_headers;
		long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), 0);

		if (weapon_index != NONE &&
			((s_weapon_definition const *)g_tag_instances[((s_unit_action_header *)objects->data)[weapon_index & 0xffff].unit->definition_index & 0xffff].bytes)->reload_style == 3)
		{
			unit_request_by_type(unit_index, _unit_request_overheated);
		}
	}
	else if (name == _animation_offhand_fire_1)
	{
		s_record_pool *objects = g_object_headers;
		long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), 1);

		if (weapon_index != NONE &&
			((s_weapon_definition const *)g_tag_instances[((s_unit_action_header *)objects->data)[weapon_index & 0xffff].unit->definition_index & 0xffff].bytes)->reload_style == 3)
		{
			unit_request_by_type(unit_index, _unit_request_offhand_overheated);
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
	unit_action_restore_after_pose(unit_index, _animation_mode_default, _animation_idle);

	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));

	memset(actions->active, 0, sizeof(actions->active));
	actions->pose_mode = _unit_pose_none;
}

/* Tells whether a unit has an animation in its present mode. With alternate given, a unit in mode 0x6000085
   may also have it in mode 0x6000086; alternate then tells that it was found there. */
// @retail 0xe7020
bool unit_action_animation_has_requested(long unit_index, bool *alternate, long name)
{
	bool result = false;

	if (alternate)
		*alternate = false;
	if (unit_animation_has_overlay(unit_index, _string_id_current, name))
	{
		result = true;
	}
	else if (unit_animation_has_action(unit_index, _string_id_current, name))
	{
		result = true;
	}
	else if (alternate)
	{
		long mode_name;
		long action_name;

		if (unit_animation_get_current_names(unit_index, &mode_name, &action_name) && mode_name == _animation_mode_after_script &&
			(unit_animation_has_overlay(unit_index, _animation_mode_default, name) || unit_animation_has_action(unit_index, _animation_mode_default, name)))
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
		action_type = _unit_request_weapon_switch;
		mode = 0;
		name = magazine_index != 0 ? _animation_reload_1 : _animation_reload_0;
	}
	else
	{
		action_type = _unit_request_offhand_weapon_switch;
		mode = 3;
		name = magazine_index != 0 ? _animation_offhand_reload_1 : _animation_offhand_reload_0;
	}

	if (!unit_animation_blocks_new_action(unit_index))
	{
		s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

		if (!(TEST_FIELD_BIT((unit->state_flags >> 25) & 1) ||
			TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(unit), _unit_request_throw_grenade))))
		{
			if (unit_action_active(unit_index, action_type) &&
				unit_inventory_weapon_index(unit_index, unit->weapon_slots[secondary]) != NONE)
			{
				unit_action_interrupt(unit_index, action_type);
			}
			unit_action_interrupt(unit_index, _unit_request_melee);
			unit_action_interrupt(unit_index, _unit_request_melee_attack);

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
	long secondary = request->type > _unit_request_reload_1;
	long magazine_index;

	switch (request->type)
	{
	case _unit_request_reload_0:
	case _unit_request_offhand_reload_0:
		magazine_index = 0;
		break;
	case _unit_request_reload_1:
	case _unit_request_offhand_reload_1:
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

	if (type > _unit_request_reload_1)
		weapon_index = unit_inventory_weapon_index(unit_index, UNIT_ACTION_UNIT_GET(unit_index)->secondary_weapon_index);
	else
		weapon_index = unit_inventory_weapon_index(unit_index, UNIT_ACTION_UNIT_GET(unit_index)->current_weapon_index);

	switch (type)
	{
	case _unit_request_reload_0:
	case _unit_request_offhand_reload_0:
		slot_index = 0;
		break;
	case _unit_request_reload_1:
	case _unit_request_offhand_reload_1:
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

	if (type > _unit_request_reload_1)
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
	case _unit_request_fire_0:
	case _unit_request_fire_1:
	case _unit_request_offhand_fire_0:
	case _unit_request_offhand_fire_1:
		blend = 0.0f;
	case _unit_request_chamber_0:
	case _unit_request_chamber_1:
	case _unit_request_charge_0:
	case _unit_request_charge_1:
	case _unit_request_overheat:
	case _unit_request_overheated:
	case _unit_request_recover:
		mode = 0;
		break;
	case _unit_request_offhand_chamber_0:
	case _unit_request_offhand_chamber_1:
	case _unit_request_offhand_charge_0:
	case _unit_request_offhand_charge_1:
	case _unit_request_offhand_overheat:
	case _unit_request_offhand_overheated:
	case _unit_request_offhand_recover:
		mode = 3;
		break;
	default:
		__assume(0);
	}

	switch (request->type)
	{
	case _unit_request_fire_0:
		name = _animation_fire_0;
		break;
	case _unit_request_fire_1:
		name = _animation_fire_1;
		break;
	case _unit_request_chamber_0:
		name = _animation_chamber_0;
		break;
	case _unit_request_chamber_1:
		name = _animation_chamber_1;
		break;
	case _unit_request_charge_0:
		name = _animation_charge_0;
		break;
	case _unit_request_charge_1:
		name = _animation_charge_1;
		break;
	case _unit_request_offhand_fire_0:
		name = _animation_offhand_fire_0;
		break;
	case _unit_request_offhand_fire_1:
		name = _animation_offhand_fire_1;
		break;
	case _unit_request_offhand_chamber_0:
		name = _animation_offhand_chamber_0;
		break;
	case _unit_request_offhand_chamber_1:
		name = _animation_offhand_chamber_1;
		break;
	case _unit_request_offhand_charge_0:
		name = _animation_offhand_charge_0;
		break;
	case _unit_request_offhand_charge_1:
		name = _animation_offhand_charge_1;
		break;
	case _unit_request_overheat:
		name = _animation_overheat;
		break;
	case _unit_request_overheated:
		name = _animation_overheated;
		break;
	case _unit_request_recover:
		name = _animation_recover;
		break;
	case _unit_request_offhand_overheat:
		name = _animation_offhand_overheat;
		break;
	case _unit_request_offhand_overheated:
		name = _animation_offhand_overheated;
		break;
	case _unit_request_offhand_recover:
		name = _animation_offhand_recover;
		break;
	default:
		__assume(0);
	}
	return unit_animation_play_name(unit_index, name, blend, NULL, mode);
}

/* what an object is created from (object_placement_set_defaults, object_new_from_placement) */
/* a grenade type of the game globals (0x2c bytes) */
struct s_unit_action_grenade
{
	byte unknown00[0x28];
	long projectile_tag_index;
};

/* Creates a grenade in the unit's hand. Units with actors and cancelled throws spend no grenades. If
   creation fails, the animated throw waits for its animation to end. */
// @retail 0xe7730
void __stdcall unit_action_create_held_grenade(long unit_index)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);

	if (unit->current_grenade_index != NONE)
	{
		s_tag_header_globals *globals = g_globals_tag;
		s_unit_action_grenade *grenade = globals->grenade_type_count ?
			&globals->action_grenades[unit->current_grenade_index] : NULL;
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
			s_object_placement_data data;

			object_find_markers(unit_index, _marker_grenade, &marker, 1, false);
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

/* the definition of the seat a unit sits in (0xb0 bytes); it must sit in one */
PRIVATE __forceinline s_unit_seat_definition *unit_action_seat_get(s_unit_action_unit *unit)
{
	byte *parent_definition = g_tag_instances[UNIT_ACTION_UNIT_GET(unit->parent_object_index)->definition_index & 0xffff].bytes;

	return (s_unit_seat_definition *)(*(byte **)(parent_definition + 0x1cc) + unit->seat_index * 0xb0);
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
		s_unit_seat_definition *seat = unit_action_seat_get(unit);

		if (TEST_FIELD_BIT((seat->flag_bits >> 11) & 1))
		{
			attach = true;
			marker_name = seat->grenade_marker_name;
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
					s_unit_action_grenade_throw *throw_globals = g_globals_tag->grenade_throw_settings;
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

void unit_action_face_aim(long unit_index);
void unit_set_first_person_state(long unit_index, long type);
long effect_start_at_object_position(long object_index, s_effect_owner const *owner, real scale_a, long tag_index, real scale_b,
	point3f const *origin, vector3f const *direction);

/* the definition of the grenade type that a unit has selected */
PRIVATE inline s_unit_action_grenade *unit_action_grenade_get(s_unit_action_unit *unit)
{
	s_tag_header_globals *globals = g_globals_tag;

	return globals->grenade_type_count ?
		&globals->action_grenades[unit->current_grenade_index] : NULL;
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

		if (unit->object_type != _object_kind_biped || weapon_blocks_grenades(weapon_index))
			goto done;
		if ((unit_animation_blocks_new_action(unit_index) || (TEST_FIELD_BIT((UNIT_ACTION_UNIT_GET(unit_index)->state_flags >> 25) & 1))) &&
			!throw_request->immediate)
		{
			goto done;
		}

		bool animate = true;

		if (unit->parent_object_index != NONE && unit->seat_index != NONE)
		{
			s_unit_seat_definition *seat = unit_action_seat_get(unit);
			dword seat_flags = seat->flag_bits;

			if (!(TEST_FIELD_BIT((seat_flags >> 5) & 1)))
				animate = false;
			if (TEST_FIELD_BIT((seat_flags >> 11) & 1))
			{
				long marker_name = seat->grenade_marker_name;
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
				long player_value = PLAYER_DATUM_AT(unit_get_player_index(unit_index))->user_index;

				if (player_value != NONE)
					new_hud_flash_warning_icon(player_value, 0, 1, NONE);
			}
		}
		else
		{
			if (!throw_request->immediate && TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(actions, _unit_request_throw_grenade)))
				goto done;

			c_animation_channel *channel = NULL;

			/* from here on animate tells that the weapon is overheated, which has its own throw animation */
			animate = unit_weapon_is_awaiting_recovery(unit_index, 0);
			unit_action_interrupt(unit_index, _unit_request_throw_grenade);
			unit_action_interrupt(unit_index, _unit_request_weapon_switch);
			unit_action_interrupt(unit_index, _unit_request_offhand_weapon_switch);
			unit_action_interrupt(unit_index, _unit_request_reload_0);
			unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);
			unit_action_interrupt(unit_index, _unit_request_melee_attack);
			unit_request_by_type(unit_index, _unit_request_offhand_drop_weapon);

			if (throw_request->immediate)
			{
				actions->grenade_state = 1;
				actions->grenade_throw_count = 0;
				actions->grenade_cancelled = false;
				unit_action_create_held_grenade(unit_index);
				unit_action_release_grenade(unit_index, false, &throw_request->origin, &throw_request->direction);
				goto done;
			}

			if (!(animate && unit_animation_play_name(unit_index, _animation_throw_grenade_alternate, 0.1335f, &channel, 0)) &&
				!unit_animation_play_name(unit_index, _animation_throw_grenade, 0.1335f, &channel, 0))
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
				unit_set_first_person_state(unit_index, animate ? _first_person_throw_grenade_alternate : _first_person_throw_grenade);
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
			actions->active[0] |= k_unit_request_throw_grenade_flag;
	}
done:
	return result;
}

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
		if (!unit_animation_is_playing_name(unit_index, _animation_throw_grenade) && !unit_animation_is_playing_name(unit_index, _animation_throw_grenade_alternate))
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
	/* Hand 0 is the primary right hand and hand 1 is the left, so !primary selects the hand. */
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
		unit_set_first_person_state(unit_index, primary ? _first_person_remove : _first_person_offhand_remove);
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
		long name = primary ? _animation_put_away : _animation_offhand_put_away;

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
				unit_set_first_person_state(unit_index, primary ? _first_person_put_away : _first_person_offhand_put_away);
			result = unit_animation_play_name(unit_index, name, 0.267f, NULL, primary ? 0 : 3) ? immediate : true;
		}
		if (result)
			unit_action_stow_weapon(unit_index, primary);
	}
	return result;
}

void __stdcall weapon_begin_draw(long weapon_index, bool silent, bool immediate);

/* Gives a unit the animations for an empty hand (0x7000001) or, in a seat that controls the vehicle's weapon
   but does not steer, those for that weapon. */
// @retail 0xe8620
void __stdcall unit_action_reset_weapon_animations(long unit_index, bool flag)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	long state_name = _string_id_default;
	long action_name = _string_id_default;

	if (unit->parent_object_index != NONE && unit->seat_index != NONE)
	{
		s_unit_seat_definition *seat = unit_action_seat_get(unit);
		long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit->parent_object_index), 0);

		if (TEST_FIELD_BIT(seat->flags.controls_weapon) && !TEST_FIELD_BIT(seat->flags.can_steer) && weapon_index != NONE)
		{
			s_weapon_definition const *weapon_definition = (s_weapon_definition const *)g_tag_instances[UNIT_ACTION_UNIT_GET(weapon_index)->definition_index & 0xffff].bytes;

			state_name = weapon_definition->animation_weapon_class;
			action_name = weapon_definition->animation_weapon_type;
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
	is_vehicle = ((dword)(1 << unit->object_type) >> _object_kind_vehicle) & 1;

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
			s_weapon_definition const *weapon_definition = (s_weapon_definition const *)g_tag_instances[UNIT_ACTION_UNIT_GET(weapon_index)->definition_index & 0xffff].bytes;
			long state_name = weapon_definition->animation_weapon_class;

			if (has_other)
				state_name = _animation_dual_weapon_class;
			if (unit_animation_supports_weapon(unit_index, unknown, state_name, weapon_definition->animation_weapon_type) || is_vehicle)
			{
				unit_animation_set_weapon(unit_index, weapon_definition->animation_weapon_type, state_name, primary);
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
				long type = _first_person_draw;
				if (primary)
				{
					if (animate)
						type = _first_person_draw_alternate_0;
				}
				else
				{
					type = _first_person_offhand_draw;
					if (animate)
						type = _first_person_draw_alternate_0;
				}
				unit_set_first_person_state(unit_index, type);
			}
			unit_zoom_cancel(unit_index, 0);
			if (immediate || has_other && primary)
				return;
			if (animate &&
				unit_animation_play_name(unit_index, primary ? _animation_draw_alternate : _animation_offhand_draw_alternate, 0.267f, NULL, primary ? 0 : 3))
			{
				return;
			}
			unit_animation_play_name(unit_index, primary ? _animation_draw : _animation_offhand_draw, 0.267f, NULL, primary ? 0 : 3);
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

/* Switches the weapon in the first hand (type 8) or the second (type 18) to that of the desired slot. The
   action stays active while the old weapon is being put away. */
// @retail 0xe8980
bool __stdcall unit_action_weapon_switch(long unit_index, s_unit_request *request)
{
	s_unit_request_weapon_switch *switch_request = (s_unit_request_weapon_switch *)request;
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	bool primary = request->type == _unit_request_weapon_switch;
	long hand = !primary;
	bool result = false;

	if (switch_request->immediate ||
		unit->weapon_slots[hand] != (&unit->current_weapon_index)[hand] && !unit_animation_blocks_new_action(unit_index) &&
		!TEST_FIELD_BIT((UNIT_ACTION_UNIT_GET(unit_index)->state_flags >> 25) & 1) && !unit_action_active(unit_index, _unit_request_throw_grenade))
	{
		long weapon_index = unit_inventory_weapon_index(unit_index, UNIT_ACTION_UNIT_GET(unit_index)->weapon_slots[hand]);

		if (unit->weapon_slots[hand] == NONE || weapon_index != NONE && unit_can_ready_weapon(unit_index, NONE, weapon_index))
		{
			unit_action_interrupt(unit_index, _unit_request_reload_0);
			unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);
			unit_action_interrupt(unit_index, _unit_request_melee_attack);
			unit_action_interrupt(unit_index, _unit_request_throw_grenade);
			if (unit_action_holster_weapon(unit_index, switch_request->immediate, switch_request->silent, primary))
			{
				unit_action_draw_weapon(unit_index, _string_id_current, switch_request->silent, switch_request->silent, primary);
			}
			else
			{
				long type = primary ? _unit_request_weapon_switch : _unit_request_offhand_weapon_switch;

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
	bool primary = type == _unit_request_weapon_switch;
	long hand = !primary;
	bool result = true;

	if (unit->weapon_slots[hand] == (&unit->current_weapon_index)[hand])
	{
		if (unit_animation_stop_name(unit_index, primary ? _animation_put_away : _animation_offhand_put_away))
		{
			long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), hand);

			if (weapon_index != NONE)
			{
				weapon_notify_player_view(weapon_index, _first_person_idle);
				weapon_return_from_stowed_state(weapon_index);
			}
		}
		result = false;
	}
	else if (!unit_animation_blocks_new_action(unit_index) && unit_action_holster_weapon(unit_index, false, false, primary))
	{
		unit_action_draw_weapon(unit_index, _string_id_current, false, false, primary);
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
	bool primary = type == _unit_request_weapon_switch;

	if (bit_vector_test(UNIT_ACTIONS_GET(unit)->active, type))
	{
		unit_action_holster_weapon(unit_index, true, false, primary);
		unit_action_draw_weapon(unit_index, _string_id_current, false, false, primary);
	}
}

/* Draws the new weapon when the animation that puts the old one away has ended. */
// @retail 0xe8d10
void __stdcall unit_action_weapon_switch_finished(long unit_index, long type)
{
	bool primary = type == _unit_request_weapon_switch;

	unit_action_holster_weapon(unit_index, true, false, primary);
	unit_action_draw_weapon(unit_index, _string_id_current, false, false, primary);
}

/* the local user a player belongs to, NONE for a player of another machine */
PRIVATE inline short player_get_user_index(long player_index)
{
	return PLAYER_DATUM_AT(player_index)->user_index;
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
	bool primary = request->type == _unit_request_drop_weapon;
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
		unit_action_interrupt(unit_index, _unit_request_weapon_switch);
		unit_action_interrupt(unit_index, _unit_request_offhand_weapon_switch);
		unit_action_interrupt(unit_index, _unit_request_reload_0);
		unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);
		unit_action_interrupt(unit_index, _unit_request_melee_attack);
		unit_action_interrupt(unit_index, _unit_request_throw_grenade);
		unit_action_stow_weapon(unit_index, primary);
		unit_remove_weapon_from_slot(unit_index, slot, mode, flag);
		unit_action_draw_weapon(unit_index, _string_id_current, false, false, primary);

		if (unit_get_player_index(unit_index) != NONE)
		{
			long value = player_get_user_index(unit_get_player_index(unit_index));

			if (value != NONE)
				hud_message_expire_item_count(value, UNIT_ACTION_UNIT_GET(weapon_index)->definition_index);
		}
		result = true;
	}
	return result;
}

/* Picks up a weapon that nobody holds (type 20), if unit_get_weapon_pickup_options allows the way that the
   mode asks for. */
// @retail 0xe9000
bool __stdcall unit_action_pickup_weapon(long unit_index, s_unit_request *request)
{
	s_unit_action_unit *weapon = UNIT_ACTION_UNIT_GET(request->weapon_pickup.weapon_index);
	bool result = false;
	bool modes[4];

	if (*(long *)((byte *)weapon + 0x154) == NONE && unit_get_weapon_pickup_options(unit_index, request->weapon_pickup.weapon_index, modes))
	{
		bool allowed;

		switch (request->weapon_pickup.mode)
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
			unit_action_interrupt(unit_index, _unit_request_weapon_switch);
			unit_action_interrupt(unit_index, _unit_request_offhand_weapon_switch);
			unit_action_interrupt(unit_index, _unit_request_reload_0);
			unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);
			unit_action_interrupt(unit_index, _unit_request_melee_attack);
			unit_action_interrupt(unit_index, _unit_request_throw_grenade);
			if (unit_give_weapon(unit_index, request->weapon_pickup.weapon_index, request->weapon_pickup.mode))
			{
				hud_message_show_item_pickup(weapon->definition_index,
					unit_get_player_index(unit_index) == NONE ? NONE : player_get_user_index(unit_get_player_index(unit_index)));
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
	long player_index = request->weapon_trade.player_index;
	bool given = false;

	if (unit->player_index == NONE)
	{
		long player_unit_index = PLAYER_DATUM_AT(player_index)->unit_index;
		long weapon_index = unit_action_pool_hand_weapon_get(objects, unit_index, 0);
		long other_weapon_index = unit_action_pool_hand_weapon_get(other_objects, player_unit_index, 0);

		if (weapon_index != NONE)
		{
			s_unit_request drop;

			drop.type = _unit_request_drop_weapon;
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
						ai_on_weapon_trade(unit->actor_index, weapon_index, request->weapon_trade.player_index, other_weapon_index);
					else
						ai_on_weapon_trade(unit->actor_index, weapon_index, request->weapon_trade.player_index, NONE);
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

	for (long child_index = ((s_object_common_datum *)unit)->first_child_index; child_index != NONE; )
	{
		s_unit_action_header *header = UNIT_ACTION_HEADER_GET(child_index);
		s_unit_action_unit *child = header->unit;

		if ((TEST_FIELD_BIT((child->object_flags >> 26) & 1)) && ((1 << header->type) & k_object_unit_mask) && unit_action_play_animation_tree(child_index, name))
			result = true;
		child_index = ((s_object_common_datum *)child)->next_sibling_index;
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
bool __stdcall unit_action_begin_opening(long unit_index, s_unit_request *request)
{
	return unit_action_pause(unit_index, request, _animation_open);
}

/* Closes a vehicle (type 24, see vehicle_seat_request_closing). */
// @retail 0xe9500
bool __stdcall unit_action_begin_closing(long unit_index, s_unit_request *request)
{
	return unit_action_pause(unit_index, request, _animation_close);
}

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
			unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current, _animation_idle, blend, 0, 0);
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
			s_unit_definition *definition = (s_unit_definition *)g_tag_instances[unit->definition_index & 0xffff].bytes;
			s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
			long state_name = unit_animation_get_name(unit_index);
			long name = NONE;
			bool airborne = false;

			if (unit->object_type == _object_kind_biped)
				airborne = biped_is_airborne(unit_index);
			if (state_name == _animation_rising)
			{
				name = _animation_melee_rising;
			}
			else if (airborne || state_name == _animation_airborne)
			{
				name = _animation_melee_airborne;
			}
			else
			{
				switch (melee->melee_type)
				{
				case 0:
					name = _animation_melee;
					break;
				case 1:
					name = _animation_melee_variant_1;
					break;
				case 2:
					name = _animation_melee_variant_2;
					break;
				case 3:
					name = _animation_melee_variant_3;
					break;
				}
			}

			if (unit_action_play_facing_animation(unit_index, name, true, melee->face ? &melee->facing : NULL, NULL))
			{
				if (TEST_FIELD_BIT((definition->unit.flags >> 8) & 1))
					unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current, _animation_death_grounded, 0.0f, 0, 2);
				actions->active[0] |= k_unit_request_melee_flag;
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
	{ _animation_melee_random_0, _first_person_melee_random_0, _animation_melee_random_0 },
	{ _animation_melee_random_1, _first_person_melee_random_1, _animation_melee_random_1 },
	{ _animation_melee_random_2, _first_person_melee_random_2, _animation_melee_random_2 },
	{ _animation_melee_random_3, _first_person_melee_random_3, _animation_melee_random_3 },
};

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
	bool is_biped = (byte)(1 << unit->object_type) & k_object_biped_flag;
	long name = NONE;
	long type;
	long first_person_name = NONE;
	bool result = false;

	long current = TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index)), _unit_request_melee_attack)) ? actions->melee_name : NONE;

	switch (current)
	{
	case _animation_melee_first:
		if (mode == 1)
		{
			name = _animation_melee_second;
			type = _first_person_melee_second;
			first_person_name = name;
		}
		else
		{
			name = _animation_melee_after_first;
			type = _first_person_melee_after_first;
		}
		break;
	case _animation_lunge:
		name = _animation_lunge_strike;
		type = _first_person_lunge_strike;
		first_person_name = name;
		break;
	case _animation_melee_second:
		if (mode == 1)
		{
			name = _animation_melee_third;
			type = _first_person_melee_third;
			first_person_name = name;
		}
		else
		{
			name = _animation_melee_after_second;
			type = _first_person_melee_after_second;
		}
		break;
	case _animation_airborne_lunge:
		name = _animation_airborne_lunge_strike;
		type = _first_person_airborne_lunge_strike;
		first_person_name = name;
		break;
	case NONE:
	case _animation_melee_random_0:
	case _animation_melee_random_1:
	case _animation_melee_random_2:
	case _animation_melee_random_3:
		if (mode == 2)
		{
			if (is_biped && biped_is_airborne(unit_index))
			{
				name = _animation_airborne_lunge;
				type = _first_person_airborne_lunge;
				first_person_name = name;
			}
			else
			{
				name = _animation_lunge;
				type = _first_person_lunge;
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
				if (name == NONE && first_person_weapon_animation_get(weapon_index, _animation_melee_first, NULL))
				{
					name = _animation_melee_first;
					type = _first_person_melee_first;
					first_person_name = name;
				}
			}
			if (name == NONE)
			{
				name = _animation_melee;
				type = _first_person_melee;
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
			case _animation_melee_first:
			case _animation_melee_second:
			case _animation_melee_third:
			case _animation_melee_random_1:
			case _animation_melee_random_2:
			case _animation_melee_random_3:
				if (!unit_action_play_facing_animation(unit_index, _animation_melee_random_0, false, NULL, &channel))
					unit_action_play_facing_animation(unit_index, _animation_melee, false, NULL, &channel);
				break;
			case _animation_melee_random_0:
				unit_action_play_facing_animation(unit_index, _animation_melee, false, NULL, &channel);
				break;
			}
		}
		unit_set_first_person_state(unit_index, type);
		if (name != _animation_lunge && name != _animation_airborne_lunge)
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

				if (((s_unit_record *)unit)->aim_target.primary_aim_strength >= 1.0f)
					lunge_target_index = ((s_unit_record *)unit)->aim_target.target_object_index;
				if (lunge_target_index == NONE || !object_try_get_bounded(lunge_target_index, k_object_unit_mask))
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
			actions->active[0] |= k_unit_request_melee_attack_flag;
			actions->melee_name = name;
			actions->melee_flags = flags;
			/* Forward speed above 90 percent of the player speed at +0x2c gives about half scale.
			   More than 15 airborne ticks override that with full scale for a biped. */
			actions->melee_damage_scale = 0;
			actions->melee_counter = 0;

			byte *melee_globals = g_globals_tag->player_information;

			if (*(real *)(melee_globals + 0x2c) > 0.0f && dot3f(&unit->linear_velocity, &unit->forward) / *(real *)(melee_globals + 0x2c) > 0.9f)
			{
				actions->melee_damage_scale = 0x7f;
			}
			if (unit->object_type == _object_kind_biped && *((char *)UNIT_ACTION_UNIT_GET(unit_index) + 0x399) > 0xf)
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
		s_weapon_definition const *weapon_definition = (s_weapon_definition const *)g_tag_instances[weapon->definition_index & 0xffff].bytes;

		if ((TEST_FIELD_BIT((weapon_definition->flags >> 9) & 1)) ||
			*((byte *)weapon + 0x20c) == 1 || *((byte *)weapon + 0x20c) == 2)
			can_melee = false;
	}

	s_unit_action_unit *current = ((s_unit_action_header *)objects->data)[unit_index & 0xffff].unit;

	if ((TEST_FIELD_BIT((current->state_flags >> 25) & 1)) || TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(current), _unit_request_throw_grenade)))
		can_melee = false;
	if (!(TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(current), _unit_request_melee_attack)) &&
		(actions->melee_end_ticks == NONE || actions->melee_counter < actions->melee_end_ticks)) && can_melee)
	{
		unit_action_interrupt(unit_index, _unit_request_weapon_switch);
		unit_action_interrupt(unit_index, _unit_request_offhand_weapon_switch);
		unit_action_interrupt(unit_index, _unit_request_reload_0);
		unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);

		s_unit_request stop;

		memset(&stop, 0, sizeof(stop));
		stop.type = _unit_request_offhand_drop_weapon;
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
		if (actions->melee_name == _animation_lunge || actions->melee_name == _animation_airborne_lunge)
		{
			real seconds = actions->melee_name == _animation_airborne_lunge ? 0.22f : 0.15f;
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
		actions->active[0] &= ~k_unit_request_melee_attack_flag;
		actions->melee_name = NONE;
	}
	return result;
}

// @retail 0xea1c0
void __stdcall unit_action_melee_attack_interrupted(long unit_index, long type)
{
	UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index))->melee_name = NONE;
}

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
			if (UNIT_ACTIONS_GET(unit_ref)->pose_mode != _unit_pose_none)
				unit_action_reset(unit_index);

			s_unit_action_header *header = (s_unit_action_header *)(g_object_headers->data + (unit_index & 0xffff) * 12);

			if ((1 << UNIT_ACTION_HEADER_GET(unit_index)->type) & k_object_biped_flag)
			{
				long state = *((byte *)header->unit + 0x3dc);

				if (state == 4 || state == 5)
					biped_restore_default_physics(unit_index);
			}
			unit_action_interrupt(unit_index, _unit_request_vehicle_exit);
			unit_action_interrupt(unit_index, _unit_request_vehicle_entry);
			unit_action_interrupt(unit_index, _unit_request_vehicle_ejection);
			if (type != _unit_request_vehicle_board)
				unit_action_interrupt(unit_index, _unit_request_vehicle_board);

			long state_name = NONE;

			if (!keep_animation)
				state_name = unit_choose_seat_entry_animation(unit_index, seat_index, vehicle_index, 0, 0);

			bool is_vehicle = TEST_FIELD_BIT(((1u << UNIT_ACTION_HEADER_GET(unit_index)->type) >> _object_kind_vehicle) & 1);
			s_unit_action_unit *vehicle = UNIT_ACTION_UNIT_GET(vehicle_index);
			s_unit_seat_definition *seat = (s_unit_seat_definition *)(*(byte **)(g_tag_instances[vehicle->definition_index & 0xffff].bytes + 0x1cc) + seat_index * 0xb0);

			if (unit->player_index != NONE)
				object_definition_request_with_bitmaps(unit->definition_index);
			unit_free_hands_for_seat(unit_index);

			s_unit_action_unit *current = UNIT_ACTION_UNIT_GET(unit_index);
			transform4x3f const *field_50 =
				(transform4x3f const *)((byte *)current + *(short *)((byte *)current + 0x116));
			s_object_marker marker;
			transform4x3f relative;

			object_find_markers(vehicle_index, seat->marker_name, &marker, 1, false);
			{
				transform4x3f inverse;

				matrix4x3_invert(&marker.matrix, &inverse);
				matrix4x3_concatenate(&inverse, field_50, &relative);
			}
			object_attach_by_markers(vehicle_index, seat->marker_name, unit_index, 0);
			unit->seat_index = seat_index;
			current = UNIT_ACTION_UNIT_GET(unit_index);
			if (current->replication_entity_index != NONE)
				simulation_entity_mark_changed(current->replication_entity_index, 0x800);
			vehicle_update_driver_and_gunner(vehicle_index);

			if (!is_vehicle)
			{
				/* Drop the second weapon and stow an unusable first weapon. A weapon that cannot be
				   stowed is dropped unless the game allows the carrier to use vehicles. */
				unit_request_by_type(unit_index, _unit_request_offhand_drop_weapon);

				long weapon_index = unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), 0);

				if (weapon_index == NONE)
				{
					unit_action_reset_weapon_animations(unit_index, true);
				}
				else if (!unit_can_ready_weapon(unit_index, NONE, weapon_index))
				{
					if (weapon_cannot_be_put_away(weapon_index) && !(g_current_game->game_type == 2 && game_engine_carrier_can_use_vehicles()))
					{
						s_unit_request drop;

						drop.type = _unit_request_drop_weapon;
						*((bool *)&drop + 4) = true;
						unit_action_drop_weapon(unit_index, &drop);
					}
					else
					{
						unit_action_stow_weapon(unit_index, true);
					}
					unit_action_reset_weapon_animations(unit_index, true);
				}
				long seat_name = seat->label;

				unit_animation_base_change(unit_index, seat_name, _string_id_current, _string_id_current,
					state_name == NONE ? _animation_idle : state_name, 0.0f, 0, 2);
			}

			byte *seat_transform = (byte *)unit + ((s_object_common_datum *)unit)->root_node_offset;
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
			if (unit->player_index != NONE && (TEST_FIELD_BIT((seat->flag_bits >> 2) & 1)))
			{
				s_player_datum *player = PLAYER_DATUM_AT(unit->player_index);

				if (player->user_index != NONE)
					player_control_point_view(player->user_index, (vector3f const *)((byte *)vehicle + 0x150));
			}
			result = true;
			if (force)
			{
				long occupant_index = unit_seat_find_seated_child(vehicle_index, seat_index);

				if (occupant_index != unit_index && occupant_index != NONE)
				{
					s_unit_request exit;

					exit.type = _unit_request_vehicle_ejection;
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

/* Requests closure after seating. Seat flag 0 hides the rider. Flag 19 with a region index at +0xac
   overrides that choice and hides the rider only for a valid region with a state below 3. */
// @retail 0xea6b0
void __stdcall unit_action_finalize_seat_occupancy(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	if (unit->parent_object_index != NONE && unit->seat_index != NONE)
	{
		s_unit_seat_definition *seat = unit_action_seat_get(unit);

		object_hide_or_show(unit_index, (bool)(seat->flags_low & 1));
		if ((TEST_FIELD_BIT((seat->flag_bits >> 19) & 1)) && seat->affected_part_index != NONE)
		{
			unsigned char *states;
			long state_count;
			long choices;
			bool hidden = false;

			object_get_region_arrays(unit->parent_object_index, &state_count, &states, NULL, &choices);
			if (seat->affected_part_index < state_count)
				hidden = ((char *)choices)[seat->affected_part_index * 8 + 1] < 3;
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

	if (((1 << header->type) & k_object_biped_flag) && 0.2f > (real)*((char *)unit + 0x258) * g_game_time_globals->seconds_per_tick)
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
			actions->active[0] |= k_unit_request_vehicle_entry_flag;
			vehicle_seat_request_closing(unit->parent_object_index, unit->seat_index, 0, 1);
		}
		result = true;
	}
	return result;
}

bool __stdcall unit_action_align_to_root(long unit_index, long state_name, long action_name);

/* Takes a unit out of its seat at once: opens the vehicle, puts a weapon back into its hand and stands it up
   where its body is. The next action is idle if hurried, else 0x800001e, that of a biped in the air. */
// @retail 0xea8e0
void __stdcall unit_action_leave_vehicle_seat(long unit_index, bool hurried)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	bool is_vehicle = ((1u << unit->object_type) >> _object_kind_vehicle) & 1;
	long vehicle_index = unit->parent_object_index;

	if (vehicle_index == NONE || unit->seat_index == NONE)
		return;

	long seat_index = unit->seat_index;
	long state_name = NONE;
	long action_name = NONE;

	if (!is_vehicle)
	{
		state_name = unit_animation_mode_from_stance(unit_index, false, true);
		action_name = hurried ? _animation_idle : _animation_airborne;
	}
	vehicle_seat_request_opening(vehicle_index, seat_index, 0, 0);
	((s_unit_record *)unit)->unknown250 = vehicle_index;
	((s_unit_record *)unit)->unknown254 = g_game_time_globals->game_time;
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
	if (!is_vehicle && unit->object_type == _object_kind_biped)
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
		if (unit->object_type == _object_kind_vehicle)
		{
			unit_action_leave_vehicle_seat(unit_index, false);
		}
		else
		{
			if (!unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current, _animation_exit, 0.0f, 0, 2))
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

/* Gets out of a vehicle (type 29), unless the unit is getting out, boarding or being thrown out already. The
   byte at +4 of the request makes the exit hurried. */
// @retail 0xeab80
bool __stdcall unit_action_vehicle_exit(long unit_index, s_unit_request *request)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	bool result = false;

	if (!unit_action_active(unit_index, _unit_request_vehicle_exit) && !unit_action_active(unit_index, _unit_request_vehicle_board) &&
		!unit_action_active(unit_index, _unit_request_vehicle_ejection))
	{
		unit_action_interrupt(unit_index, _unit_request_vehicle_exit);
		unit_action_interrupt(unit_index, _unit_request_vehicle_entry);
		unit_action_interrupt(unit_index, _unit_request_vehicle_board);
		unit_action_interrupt(unit_index, _unit_request_vehicle_ejection);
		*((byte *)unit + 0x258) = 0;
		if (unit_action_start_dismount(unit_index))
		{
			actions->active[0] |= k_unit_request_vehicle_exit_flag;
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

/* The rider leaves with the velocity of the exit animation and wakes if death was requested. */
// @retail 0xeac90
void __stdcall unit_action_exit_with_velocity(long unit_index, bool hurried, bool request_death)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_object_definition *definition = (s_object_definition *)g_tag_instances[unit->definition_index & 0xffff].bytes;
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & 0xffff].bytes;
	byte *graph = g_tag_instances[model->render_model_index & 0xffff].bytes;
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
	if (request_death && unit_index != NONE)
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
	long action_name;
	long mode_name;

	unit_animation_get_current_names(unit_index, &mode_name, &action_name);
	if (action_name != _animation_exit)
		unit_action_start_dismount(unit_index);
	if (((1 << UNIT_ACTION_HEADER_GET(unit_index)->type) & k_object_biped_flag) && 0.2f > (real)*((char *)unit + 0x258) * g_game_time_globals->seconds_per_tick)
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
		s_unit_record *unit_object = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
		short team = NONE;
		s_unit_child_iterator iterator;
		byte *occupant;

		if (unit_object)
			team = unit_object->team;
		iterator.object_index = vehicle_index;
		iterator.unit_index = NONE;
		iterator.seat_index = NONE;
		iterator.next_index = ((s_object_common_datum *)vehicle)->first_child_index;
		for (occupant = (byte *)attached_unit_iterator_next(&iterator); occupant; occupant = (byte *)attached_unit_iterator_next(&iterator))
		{
			if (iterator.seat_index == seat_index)
			{
				byte *other = (byte *)object_try_get(iterator.unit_index, k_object_unit_mask);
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
				s_unit_seat_definition *seat = (s_unit_seat_definition *)(*(byte **)(parent_unit_tag + 0x1cc) + iterator.seat_index * 0xb0);

				if (TEST_FIELD_BIT((seat->flag_bits >> 11) & 1) && seat->boarding_target_seat == seat_index &&
					(*(long *)(occupant + 0x13c) != NONE || unit_action_active(iterator.unit_index, _unit_request_vehicle_board)))
				{
					result = false;
					break;
				}
			}
		}
	}
	return result;
}

/* Boards the seat of the vehicle that the unit's boarding seat is for (type 31).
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

		if ((1 << vehicle->object_type) & k_object_unit_mask)
		{
			byte *parent_unit_tag = g_tag_instances[vehicle->definition_index & 0xffff].bytes;
			s_unit_seat_definition *seat = (s_unit_seat_definition *)(*(byte **)(parent_unit_tag + 0x1cc) + unit->seat_index * 0xb0);

			if (!TEST_FIELD_BIT(UNIT_ACTION_ACTIVE(actions, _unit_request_vehicle_board)) && TEST_FIELD_BIT((seat->flag_bits >> 11) & 1))
			{
				short board_seat_index = seat->boarding_target_seat;

				if (board_seat_index != NONE)
				{
					if (unit_action_can_board_seat(unit_index, vehicle_index, board_seat_index))
					{
						unit_action_interrupt(unit_index, _unit_request_vehicle_exit);
						unit_action_interrupt(unit_index, _unit_request_vehicle_entry);
						unit_action_interrupt(unit_index, _unit_request_vehicle_board);
						unit_action_interrupt(unit_index, _unit_request_vehicle_ejection);
						if (unit_animation_play_name(unit_index, _animation_board, 0.0f, NULL, 0))
						{
							actions->active[0] |= k_unit_request_vehicle_board_flag;
							*((byte *)unit + 0x258) = 0;
							simulation_event_send_vehicle_board(unit_index);
							if ((TEST_FIELD_BIT((seat->flag_bits >> 13) & 1)) &&
								(TEST_FIELD_BIT(((*(s_unit_seat_definition **)(parent_unit_tag + 0x1cc))[seat->boarding_target_seat].flag_bits >> 2) & 1)))
							{
								vehicle_seat_request_opening(vehicle_index, seat->boarding_target_seat, 0, 0);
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

/* Ends a boarding. If the boarding seat has flag 13, the occupant is thrown out and the unit takes the seat;
   otherwise the unit only leaves its own. */
// @retail 0xeb270
void __stdcall unit_action_complete_boarding_transfer(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	if (unit->parent_object_index == NONE || unit->seat_index == NONE)
		return;

	long vehicle_index = unit->parent_object_index;
	s_unit_seat_definition *seat = unit_action_seat_get(unit);

	if (seat->boarding_target_seat == NONE)
		return;
	if (TEST_FIELD_BIT((seat->flag_bits >> 13) & 1))
	{
		unit_eject_boarded_occupant(unit_index, 0, 1);
		unit_action_leave_vehicle_seat(unit_index, true);
		unit_action_attach_to_seat(unit_index, vehicle_index, seat->boarding_target_seat, true, type, NULL, false);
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

	if (((1 << header->type) & k_object_biped_flag) && 0.2f > (real)*((char *)unit + 0x258) * g_game_time_globals->seconds_per_tick)
	{
		biped_apply_vehicle_seat_impulse(unit_index, 1);
		(*((char *)unit + 0x258))++;
	}
	if (unit_animation_get_event_phase(unit_index, true) != 2)
		unit_eject_boarded_occupant(unit_index, 0, 0);
	return true;
}

/* Immediate ejection keeps the stored death request, while animated ejection takes it from byte 4. */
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
		unit_action_interrupt(unit_index, _unit_request_vehicle_ejection);
	if (!UNIT_ACTION_ACTIVE(UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index)), _unit_request_vehicle_ejection))
	{
		unit_action_interrupt(unit_index, _unit_request_vehicle_exit);
		unit_action_interrupt(unit_index, _unit_request_vehicle_entry);
		unit_action_interrupt(unit_index, _unit_request_vehicle_board);
		unit_action_interrupt(unit_index, _unit_request_melee_attack);
		unit_action_interrupt(unit_index, _unit_request_melee);
		unit_action_interrupt(unit_index, _unit_request_throw_grenade);
		if (*((bool *)request + 5))
		{
			unit_action_finish(unit_index, _unit_request_vehicle_ejection);
			result = true;
		}
		else if (unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current, _animation_eject, 0.0f, 0, 2))
		{
			if (*((bool *)request + 4))
				actions->flags |= 2;
			else
				actions->flags &= ~2;
			bit_vector_set(actions->active, _unit_request_vehicle_ejection, true);
			result = true;
		}
		if (result)
			vehicle_update_driver_and_gunner(vehicle_index);
	}
done:
	return result;
}

// Ejects the rider with the stored death request and forces a hard landing for a biped.
// Outside game mode 4, a player cannot enter a vehicle again for two seconds.
// @retail 0xeb520
void __stdcall unit_action_finish_forced_dismount(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	bool request_death = ((dword)UNIT_ACTIONS_GET(unit)->flags >> 1) & 1;

	if (unit->player_index != NONE)
		player_block_vehicle_entry(unit->player_index);
	unit_action_exit_with_velocity(unit_index, false, request_death);
	if ((1 << UNIT_ACTION_HEADER_GET(unit_index)->type) & k_object_biped_flag)
	{
		word *flags = (word *)((byte *)UNIT_ACTION_UNIT_GET(unit_index) + 0x348);

		*flags |= 0x40;
	}
}

// Ends the ejection when its animation no longer plays.
// @retail 0xeb5a0
bool __stdcall unit_action_vehicle_ejection_update(long unit_index, long type)
{
	bool result = unit_animation_is_playing_name(unit_index, _animation_eject);

	if (!result)
		unit_action_finish_forced_dismount(unit_index, type);
	return result;
}

struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
};

/* Turns an overturned vehicle back over (type 33); vehicle_update_flip_recovery does the turning. The way it
   goes (+0x34d) is 1 or 2 about its forward axis, by the side the flipping unit is on, and 3 or 4 about its
   side axis when it stands on end. The flipping unit notes the vehicle and the time, and answers for the
   damage that the vehicle does. */
// @retail 0xeb5d0
bool __stdcall unit_action_vehicle_flip(long unit_index, s_unit_request *request)
{
	bool result = false;
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	if (unit->object_type == _object_kind_vehicle)
	{
		if (vehicle_is_overturned(unit_index))
		{
			s_damage_owner owner;
			long flipper_index = request->vehicle_flip.flipper_index;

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

			object_get_damage_owner(request->vehicle_flip.flipper_index, &owner);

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
			current->pose_mode = _unit_pose_none;
			result = true;
		}
		else if (!(bit_vector_test(actions->active, move->type)))
		{
			vector3f facing;

			vector3f_assign(&facing, move->facing.x, move->facing.y, 0.0f);
			if (unit_action_start_positioned_pose(unit_index, _animation_mode_vertical, _unit_pose_climb, _animation_enter_vertical, &move->point, &facing))
			{
				bit_vector_set(actions->active, move->type, true);
				result = true;
			}
		}
	}
	return result;
}

/* Runs when the animation that leads into a climb has ended: starts the climb where the animation has left
   the unit, and corrects its root node so that the body does not move. */
// @retail 0xeb960
void __stdcall unit_action_vertical_entry_finished(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	transform4x3f nodes = *(transform4x3f *)((byte *)unit + ((s_object_common_datum *)unit)->node_matrices_offset);
	transform4x3f matrix;
	transform4x3f inverse;
	transform4x3f moved;
	transform4x3f object_matrix;
	transform4x3f object_inverse;
	quaternionf orientation;

	unit_action_restore_after_pose(unit_index, _animation_mode_vertical, _animation_idle);
	if (!unit_animation_get_start_matrix(unit_index, _animation_mode_vertical, _animation_idle, 3, &matrix, false))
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
		unit_action_start_positioned_pose(unit_index, _animation_mode_vertical, _unit_pose_climb, _animation_exit_vertical, (point3f const *)((byte *)request + 0x14),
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
			((s_object_common_datum *)parent)->node_matrices_offset + *((char *)unit + 0x18) * 0x34);

		matrix_transform_vector(matrix, &unit->forward, facing);
	}
}

/* The request to take cover (type 36) or to peek from it (type 37). mode 1 to 3 is the kind of cover; 0 goes
   from the present pose to the one that belongs to it. */
struct s_unit_request_cover_pose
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
		s_unit_request_cover_pose *cover_request = (s_unit_request_cover_pose *)request;
		s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
		short mode = cover_request->mode;
		point3f point;
		vector3f facing;
		long state_name;
		long context;

		if (mode != 0 && UNIT_ACTIONS_GET(unit)->pose_mode != _unit_pose_peek)
		{
			point = cover_request->point;
			facing = cover_request->facing;
			context = _animation_enter;
			switch (mode)
			{
			case 1:
				state_name = _animation_cover_1;
				break;
			case 2:
				state_name = _animation_cover_2;
				break;
			case 3:
				state_name = _animation_cover_3;
				break;
			default:
				goto done;
			}
		}
		else
		{
			object_get_world_position(unit_index, &point);
			unit_action_seat_facing_get(unit, &facing);
			context = _animation_idle;

			long current_action_name;
			long current_mode;

			if (!unit_animation_get_current_names(unit_index, &current_mode, &current_action_name))
				goto done;
			switch (current_mode)
			{
			case _animation_peek_3:
				state_name = _animation_cover_3;
				break;
			case _animation_peek_1:
				state_name = _animation_cover_1;
				break;
			case _animation_peek_2:
				state_name = _animation_cover_2;
				break;
			default:
				state_name = NONE;
				break;
			}
			if (state_name == NONE)
				goto done;
		}
		result = unit_action_start_positioned_pose(unit_index, state_name, _unit_pose_cover, context, &point, &facing);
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
		s_unit_request_cover_pose *cover_request = (s_unit_request_cover_pose *)request;
		s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
		short mode = cover_request->mode;
		point3f point;
		vector3f facing;
		long state_name;
		long context;

		if (mode != 0 && UNIT_ACTIONS_GET(unit)->pose_mode != _unit_pose_cover)
		{
			point = cover_request->point;
			facing = cover_request->facing;
			context = _animation_enter;
			switch (mode)
			{
			case 1:
				state_name = _animation_peek_1;
				break;
			case 2:
				state_name = _animation_peek_2;
				break;
			case 3:
				state_name = _animation_peek_3;
				break;
			default:
				goto done;
			}
		}
		else
		{
			object_get_world_position(unit_index, &point);
			unit_action_seat_facing_get(unit, &facing);
			context = _animation_idle;

			long current_action_name;
			long current_mode;

			if (!unit_animation_get_current_names(unit_index, &current_mode, &current_action_name))
				goto done;
			switch (current_mode)
			{
			case _animation_cover_3:
				state_name = _animation_peek_3;
				break;
			case _animation_cover_1:
				state_name = _animation_peek_1;
				break;
			case _animation_cover_2:
				state_name = _animation_peek_2;
				break;
			default:
				state_name = NONE;
				break;
			}
			if (state_name == NONE)
				goto done;
		}
		result = unit_action_start_positioned_pose(unit_index, state_name, _unit_pose_peek, context, &point, &facing);
	}
done:
	return result;
}

/* Goes into the named pose where the unit is (type 38). */
// @retail 0xebf20
bool __stdcall unit_action_play_named_pose(long unit_index, s_unit_request *request)
{
	point3f point;
	vector3f facing;

	object_get_world_position(unit_index, &point);
	unit_action_seat_facing_get(UNIT_ACTION_UNIT_GET(unit_index), &facing);

	long state_name = request->named_pose.state_name;
	long mode = request->named_pose.mode;

	return unit_action_start_positioned_pose(unit_index, state_name, mode, _animation_enter, &point, &facing);
}

/* Leaves a pose (type 39) with the exit animation, or at once if the unit has none. */
// @retail 0xec050
bool __stdcall unit_action_exit_pose(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index))->pose_mode != _unit_pose_none)
	{
		if (unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current, _animation_exit, 0.1f, 0, 0))
			result = true;
		else
			unit_action_restore_after_pose(unit_index, _animation_mode_default, _animation_idle);
	}
	return result;
}

/* Ends a pose. A biped goes into the given mode and action with its default physics, faces the way the pose
   has turned it, and gets its root node corrected so that the body does not move. Any other unit goes back
   into the physics world and into the idle animation, whatever mode and action were asked for. */
// @retail 0xec0d0
void __stdcall unit_action_restore_after_pose(long unit_index, long state_name, long action_name)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);

	if (unit->object_type == _object_kind_biped)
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
		unit_animation_base_change(unit_index, state_name, _string_id_current, _string_id_current, action_name, 0.0f, 0, 2);

		{
			byte *seat_transform = (byte *)unit + ((s_object_common_datum *)unit)->root_node_offset;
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
		actions->pose_mode = _unit_pose_none;
	}
	else
	{
		if (!TEST_FIELD_BIT((unit->havok_state_flags >> 6) & 1))
			object_physics_add_to_world(unit_index);
		unit_action_align_to_root(unit_index, _animation_mode_default, _animation_idle);
		actions->pose_mode = _unit_pose_none;
	}
}

// Returns the unit to its normal idle stance when a pose or movement animation ends.
// @retail 0xec2b0
void __stdcall unit_action_pose_exit_finished(long unit_index, long type)
{
	unit_action_restore_after_pose(unit_index, _animation_mode_default, _animation_idle);
}

/* Leaves a pose in order to fly (type 40). */
// @retail 0xec2d0
bool __stdcall unit_action_resume_flight(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (unit_action_exit_pose(unit_index, request))
	{
		dword *active = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index))->active;

		active[1] |= k_unit_request_resume_flight_flag;
		result = true;
	}
	return result;
}

/* Goes into the flying mode, with flying physics for a biped. The test is repeated to match the original's
   code. */
// @retail 0xec330
void __stdcall unit_action_resume_flight_finished(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	unit_action_restore_after_pose(unit_index, _animation_mode_flying, _animation_idle);
	if (unit->object_type == _object_kind_biped)
	{
		if (unit->object_type == _object_kind_biped)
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
	long mode = request->obstacle.mode;
	long name = NONE;

	if (mode >= 0)
	{
		if (mode > 1)
		{
			if (mode == 2)
				name = _animation_smash_right;
		}
		else
			name = _animation_smash_ahead_or_left;
	}
	if (name == NONE)
		return false;

	c_animation_channel *channel = NULL;

	unit_action_interrupt(unit_index, _unit_request_weapon_switch);
	unit_action_interrupt(unit_index, _unit_request_offhand_weapon_switch);
	unit_action_interrupt(unit_index, _unit_request_reload_0);
	unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);
	if (unit_animation_play_name(unit_index, name, 0.267f, &channel, 0))
	{
		real event_time = channel->get_event_time();

		actions->point_mode = request->obstacle.mode_byte;
		actions->point_target = request->obstacle.target_index;
		if (event_time >= 0.0f)
			actions->point_ticks = (short)unit_action_round_long((real)g_game_time_globals->ticks_per_second * event_time);
		else
			actions->point_ticks = (short)unit_action_round_long((real)g_game_time_globals->ticks_per_second * 0.8f);
		bit_vector_set(actions->active, _unit_request_smash_obstacle, true);
		return true;
	}
	unit_action_face_aim(unit_index);
	actions->point_mode = request->obstacle.mode_byte;
	actions->point_target = request->obstacle.target_index;
	actions->point_ticks = 2;
	bit_vector_set(actions->active, _unit_request_smash_obstacle, true);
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
							s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & 0xffff].bytes;

							if (model->physics_model_index != NONE)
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
											physics_model_get_body_material(model->physics_model_index, node_index, &material_index.m_index);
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
	return unit_action_start_positioned_pose(unit_index, _animation_vault, _unit_pose_vault, _animation_enter, (point3f const *)((byte *)request + 4),
		(vector3f const *)((byte *)request + 0x10));
}

/* Climbs onto an obstacle (type 43), from the point at +4 and with the facing at +0x10 of the request. */
// @retail 0xec970
bool __stdcall unit_action_climb_onto_obstacle(long unit_index, s_unit_request *request)
{
	return unit_action_start_positioned_pose(unit_index, _animation_climb, _unit_pose_climb, _animation_enter, (point3f const *)((byte *)request + 4),
		(vector3f const *)((byte *)request + 0x10));
}

/* Takes off to fly (type 44): at once if the byte at +4 of the request is set, else with an animation. */
// @retail 0xec9a0
bool __stdcall unit_action_takeoff(long unit_index, s_unit_request *request)
{
	bool result = false;

	if (*((bool *)request + 4))
	{
		if (unit_animation_base_change(unit_index, _animation_mode_flying, _string_id_current, _string_id_current, _animation_idle, 0.2f, 0, 0))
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
		result = unit_action_start_positioned_pose(unit_index, _animation_mode_flying, _unit_pose_takeoff, _animation_takeoff, &point, &facing);
	}
	return result;
}

/* Puts a biped at a point, in physics mode 4, which lets its animation move it. A landing under way ends. */
// @retail 0xe5690
void __stdcall biped_begin_animated_pose(long unit_index, point3f const *point)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);

	((s_biped_record *)unit)->landing_kind = NONE;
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

	((s_biped_record *)unit)->landing_kind = NONE;
	*((byte *)unit + 0x34e) = 0;
	*((byte *)unit + 0x34f) = 0;

	character_physics_set_mode((byte *)unit + 0x3dc, 5);
	object_set_position_and_axes(unit_index, point, NULL, NULL, NULL, false);
}

/* Puts a biped in physics mode 2, to fly. A landing under way ends. */
// @retail 0xe5750
void biped_set_flying_physics(long unit_index)
{
	s_biped_record *unit = (s_biped_record *)UNIT_ACTION_UNIT_GET(unit_index);

	character_physics_set_mode((byte *)unit + 0x3dc, 2);
	unit->landing_kind = NONE;
	unit->landing_ticks = 0;
	unit->landing_duration_ticks = 0;
}

// Goes into the flying mode, with flying physics, when the takeoff animation has ended.
// @retail 0xecb20
void __stdcall unit_action_enable_hover_after_takeoff(long unit_index, long type)
{
	unit_action_restore_after_pose(unit_index, _animation_mode_flying, _animation_idle);

	s_biped_record *unit = (s_biped_record *)UNIT_ACTION_UNIT_GET(unit_index);

	character_physics_set_mode((byte *)unit + 0x3dc, 2);
	unit->landing_kind = NONE;
	unit->landing_ticks = 0;
	unit->landing_duration_ticks = 0;
}

/* Lands a flying unit (type 47) at the point at +4 with the facing at +0x10. If the landing animation does
   not start, a biped tries to switch to idle. Only a successful switch clears its actions and restores
   walking physics on this path. */
// @retail 0xecb80
bool __stdcall unit_action_land(long unit_index, s_unit_request *request)
{
	bool result = unit_action_start_positioned_pose(unit_index, _animation_mode_flying, _unit_pose_land, _animation_land, (point3f const *)((byte *)request + 4),
		(vector3f const *)((byte *)request + 0x10));

	if (UNIT_ACTION_HEADER_GET(unit_index)->type == _object_kind_biped)
	{
		long action_name;
		long mode_name;

		unit_animation_get_current_names(unit_index, &mode_name, &action_name);
		if (!result || action_name != _animation_land)
		{
			if (unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current, _animation_idle, 8.0f, 0, 0))
			{
				s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));

				memset(actions->active, 0, sizeof(actions->active));
				actions->pose_mode = _unit_pose_none;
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
	unit_action_restore_after_pose(unit_index, _animation_mode_default, _animation_idle);

	s_unit_action_header *header = UNIT_ACTION_HEADER_GET(unit_index);

	if (header->type == _object_kind_biped)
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

	switch (request->perch_pose.animation_variant)
	{
	case 0:
		state_name = _animation_perch_0;
		break;
	case 1:
		state_name = _animation_perch_1;
		break;
	case 2:
		state_name = _animation_perch_2;
		break;
	case 3:
		state_name = _animation_perch_3;
		break;
	default:
		goto done;
	}

	long state = *((byte *)UNIT_ACTION_UNIT_GET(unit_index) + 0x3dc);
	long action_name = state == 5 || state == 4 ? _animation_idle : _animation_enter;

	result = unit_action_start_positioned_pose(unit_index, state_name, _unit_pose_perch, action_name, &request->perch_pose.point,
		&request->perch_pose.vector);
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

		actions->active[1] |= k_unit_request_leap_from_pose_flag;
		actions->leap_target = request->leap.target_vector;
		result = true;
	}
	return result;
}

/* Leaps to the point kept by unit_action_leap_from_pose. The first arc only gives the lowest speed that
   reaches it; the leap is made with 0.01 more. */
// @retail 0xecdc0
void __stdcall unit_action_leap_on_exit(long unit_index, long type)
{
	unit_action_restore_after_pose(unit_index, _animation_mode_default, _animation_idle);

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
		(UNIT_ACTION_UNIT_GET(unit_index)->object_type != _object_kind_biped || !biped_is_airborne(unit_index)) &&
		unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current, _animation_prepare_jump, 0.1f, 0, 0))
	{
		if (*((bool *)request + 4))
			unit_action_set_horizontal_facing(unit_index, (point2f const *)((byte *)request + 8));
		result = true;
	}
	return result;
}

// Makes a biped jump when the animation that prepares it has ended.
// @retail 0xecfc0
void __stdcall unit_action_jump_preparation_finished(long unit_index, long type)
{
	if (UNIT_ACTION_UNIT_GET(unit_index)->object_type == _object_kind_biped)
		biped_apply_takeoff_velocity(unit_index);
}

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
bool __stdcall unit_action_revival_hold(long unit_index, s_unit_request *request)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	transform4x3f object_matrix;
	s_object_marker marker;
	bool result = false;

	object_compute_world_transform(unit_index, &object_matrix);
	if (unit->object_type == _object_kind_biped)
		character_physics_set_mode((byte *)UNIT_ACTION_UNIT_GET(unit_index) + 0x3dc, 1);

	switch (request->revival.animation_variant)
	{
	case 0:
		result = object_find_markers(unit_index, _marker_revival_hold_0, &marker, 1, false) > 0 &&
			unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current, _animation_revival_hold_0, 0.1f, 0, 0);
		break;
	case 1:
		result = object_find_markers(unit_index, _marker_revival_hold_1, &marker, 1, false) > 0 &&
			unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current, _animation_revival_hold_1, 0.1f, 0, 0);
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

		byte *seat_transform = (byte *)unit + ((s_object_common_datum *)unit)->root_node_offset;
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

		actions->revival_hold_ticks = request->revival.hold_ticks;
		if (actions->revival_hold_ticks <= 0)
			actions->revival_hold_ticks = g_game_time_globals->ticks_per_second << 1;
		actions->active[1] |= k_unit_request_revival_hold_flag;
	}
	return result;
}

/* Counts down while either hold animation plays. At zero, starts 0xf00003a and ends the action. Replacing
   the hold animation early ends the action without that transition. */
// @retail 0xed560
bool __stdcall unit_action_revival_hold_update(long unit_index, long type)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	bool result = false;
	long action_name;
	long mode_name;

	unit_animation_get_current_names(unit_index, &mode_name, &action_name);
	if ((action_name == _animation_revival_hold_0 || action_name == _animation_revival_hold_1) && actions->revival_hold_ticks > 0)
	{
		if (--actions->revival_hold_ticks > 0)
			result = true;
		else
			unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current, _animation_revival_release, 0.1f, 0, 0);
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

	if (unit_animation_play_name(unit_index, _animation_squad_spawn, 0.0f, &channel, 0))
	{
		real event_time = channel->get_event_time();

		if (event_time >= 0.0f)
			actions->squad_spawn_ticks = (short)unit_action_round_long((real)g_game_time_globals->ticks_per_second * event_time);
		else
			actions->squad_spawn_ticks = g_game_time_globals->ticks_per_second * 3;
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
	long action_name;
	long mode_name;
	bool result;

	actions->squad_index = request->squad_spawn.squad_index;
	actions->squad_placement_index = request->squad_spawn.placement_index;
	actions->squad_spawn_ticks = NONE;
	unit_animation_get_current_names(unit_index, &mode_name, &action_name);
	if (action_name == _animation_close)
		result = unit_action_play_animation_tree(unit_index, _animation_open);
	else
		result = unit_action_play_spawn_animation(unit_index, actions);
	if (result)
		actions->active[1] |= k_unit_request_squad_spawn_flag;
	return result;
}

/* Waits until the vehicle is open, plays the spawn animation, and when its time is up spawns the squad
   member, unless bit 2 at +0x10a says that the vehicle's body is used up. */
// @retail 0xed710
bool __stdcall unit_action_squad_spawn_update(long unit_index, long type)
{
	s_unit_action_unit *unit = UNIT_ACTION_UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
	s_animation_state *state = (s_animation_state *)((byte *)unit + unit->animation_state_offset);
	long action_name;
	long mode_name;
	bool result = true;

	unit_animation_get_current_names(unit_index, &mode_name, &action_name);
	if (action_name != _animation_open || (*((byte *)state + 0x6c) & 1) || !TEST_FIELD_BIT(state->channels[0].is_playing) ||
		(state->channels[0].status_flags & 1) || (state->channels[0].status_flags & 8))
	{
		if (action_name != _animation_squad_spawn && actions->squad_spawn_ticks <= 0)
		{
			result = unit_action_play_spawn_animation(unit_index, actions);
		}
		else if (actions->squad_spawn_ticks > 0 && --actions->squad_spawn_ticks <= 0)
		{
			if (!TEST_FIELD_BIT((unit->vitality_state_flags >> 2) & 1))
				squad_spawn(1, actions->squad_index, actions->squad_placement_index, 1, 0);
			actions->squad_index = NONE;
			actions->squad_placement_index = NONE;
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
	if (unit_animation_base_change(unit_index, _animation_flinch, _string_id_current, _string_id_current, _animation_flinch, 0.2f, 0, 0) ||
		unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current, _animation_flinch, 0.2f, 0, 0))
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
	actions->active[1] |= k_unit_request_flinch_flag;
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
					s_object_placement_data data;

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

			drop.type = _unit_request_drop_weapon;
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

	if (unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current, _animation_melee_flurry, 0.2f, 0, 0))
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

void actor_behavior_record_deployed_weapon(long actor_index, long deployed_weapon_index);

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
		s_weapon_definition const *weapon_definition = (s_weapon_definition const *)g_tag_instances[((s_unit_action_header *)objects->data)[weapon_index & 0xffff].unit->definition_index & 0xffff].bytes;

		if (weapon_definition->deployed_definition_index != NONE)
		{
			s_object_marker marker;
			point3f position;
			point3f center;
			vector3f forward;
			vector3f up;

			if (object_find_markers(weapon_index, _marker_weapon_deployment, &marker, 1, false) > 0)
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
				if (collision_trace_line(k_collision_pathfinding_mask, &start, &probe, NONE, NONE, &collision))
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

			drop.type = _unit_request_drop_weapon;
			*((bool *)&drop + 4) = true;
			if (unit_action_drop_weapon(unit_index, &drop))
			{
				s_unit_action_unit *current = UNIT_ACTION_UNIT_GET(unit_index);
				s_object_placement_data data;

				object_placement_set_defaults(&data, weapon_definition->deployed_definition_index, NONE, NULL);
				data.position = position;
				data.forward = forward;
				data.up = up;

				long deployed_index = object_new_from_placement(&data);

				if (deployed_index != NONE && current->actor_index != NONE)
				{
					s_unit_request pause;

					pause.type = _unit_request_open;
					*((bool *)&pause + 4) = false;
#if GAME_BUILD
					/* The original leaves the second flag unset. If it happens to be 1, the animations of the
					   deployed weapon stay paused; the other senders of this request give false. */
					*((bool *)&pause + 5) = false;
#endif
					unit_action_begin_opening(deployed_index, &pause);
					actor_behavior_record_deployed_weapon(current->actor_index, deployed_index);
					object_request_deletion(weapon_index);
				}
			}
		}
	}
	actions->weapon_planted = true;
}

/* Starts to deploy the unit's weapon (type 53). If the byte at +4 of the request is set, the unit turns to
   the direction at +8. */
// @retail 0xede60
bool __stdcall unit_action_plant_weapon(long unit_index, s_unit_request *request)
{
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_ACTION_UNIT_GET(unit_index));
	bool result = false;

	if (unit_animation_base_change(unit_index, _animation_mode_default, _string_id_current, _string_id_current, _animation_plant_weapon, 0.2f, 0, 0))
	{
		actions->active[1] |= k_unit_request_plant_weapon_flag;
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
	long action_name;
	long mode_name;

	unit_animation_get_current_names(unit_index, &mode_name, &action_name);
	if (action_name != _animation_plant_weapon)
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

void __stdcall biped_begin_animated_pose(long unit_index, point3f const *point);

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
	bool result = unit_animation_base_change(unit_index, state_name, _string_id_current, _string_id_current, action_name, 0.1f, 0, 0);

	if (!result)
	{
		result = unit_animation_base_change(unit_index, state_name, _string_id_current, _string_id_current, _animation_idle, 0.1f, 0, 0);
	}
	if (result)
	{
		object_detach_by_type(unit_index);
		if (unit->object_type != _object_kind_biped)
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

			byte *seat_transform = (byte *)unit + ((s_object_common_datum *)unit)->root_node_offset;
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
	s_object_definition *definition = (s_object_definition *)g_tag_instances[UNIT_ACTION_UNIT_GET(unit_index)->definition_index & 0xffff].bytes;
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & 0xffff].bytes;
	byte *graph = g_tag_instances[model->render_model_index & 0xffff].bytes;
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
		unit_animation_base_change(unit_index, state_name, _string_id_current, _string_id_current, action_name, 0.0f, 0, 2);

	byte *seat_transform = (byte *)unit + ((s_object_common_datum *)unit)->root_node_offset;

	*(point3f *)(seat_transform + 0x10) = root_position;
	*(quaternionf *)seat_transform = root_orientation;
	object_refresh_nodes_and_bounds(unit_index);
	return true;
}

/* Puts a user's first person weapon in a state. Overheating (14) and recovering (15) also go to the unit as
   requests, and a shot, fired or failed (states 1 to 4), sets 0.3 seconds of the fire blend for that hand. */
// @retail 0xee680
void first_person_weapon_apply_state(long user_index, long state, long secondary, long weapon_index)
{
	if (local_player_exists(user_index))
	{
		long player_index = g_local_player_assignments->entries[user_index];

		long unit_index = PLAYER_DATUM_AT(player_index)->unit_index;

		if (unit_index != NONE)
		{
			switch (state)
			{
			case _first_person_overheat:
			{
				long request_type;
				if (secondary)
					request_type = _unit_request_offhand_overheat;
				else
					request_type = _unit_request_overheat;
				unit_request_by_type(unit_index, request_type);
				break;
			}
			case _first_person_recover:
			{
				long request_type;
				if (secondary)
					request_type = _unit_request_offhand_recover;
				else
					request_type = _unit_request_recover;
				unit_request_by_type(unit_index, request_type);
				break;
			}
			case _first_person_fire_0:
			case _first_person_fire_1:
			case _first_person_failed_shot_0:
			case _first_person_failed_shot_1:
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
		user_index = player_get_user_index(unit_get_player_index(unit_index));

	long secondary;

	switch (state)
	{
	case _first_person_offhand_put_away:
	case _first_person_offhand_draw:
	case _first_person_offhand_remove:
		secondary = true;
		break;
	default:
		secondary = false;
		break;
	}

	first_person_weapon_play_state(user_index, unit_action_hand_weapon_get(UNIT_ACTION_UNIT_GET(unit_index), secondary),
		secondary, state);
}

// Starts to draw a weapon. silent leaves out the effect. Unless immediate is set, the weapon is blocked
// until its draw animation is done, and the delay at +0x138 of its definition (in seconds) starts.
// @retail 0xfff40
void __stdcall weapon_begin_draw(long weapon_index, bool silent, bool immediate)
{
    s_object_common_datum *object = OBJECT_DATUM_AT(weapon_index);
    byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
    weapon_clear_triggers_and_magazines(weapon_index);
    weapon_change_state_and_animation(weapon_index, _weapon_state_draw, true);
    if (!silent) weapon_play_effect(weapon_index, *(long *)(definition + 0x144), NONE, 0.0f, 0.0f);
    if (immediate)
        *(short *)((byte *)object + 0x17c) = 0;
    else
    {
        *(word *)((byte *)object + 0x16c) &= ~0x20;
        *(short *)((byte *)object + 0x19e) = (short)unit_action_round_long((real)*(short *)((byte *)g_game_time_globals + 2) * *(real *)(definition + 0x138));
        *(short *)((byte *)object + 0x17c) = first_person_weapon_animation_ticks(weapon_index, _animation_draw, 1);
    }
}
