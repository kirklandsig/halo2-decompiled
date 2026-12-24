// @flags /O2 /Gr
/* The requests that make a unit act (reload, throw a grenade, enter a seat, take cover and so on): the
   table of the 60 request types with their handlers, and the call that sends a request to a unit. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"

/* the handlers of a request type; the first takes the request, the others only its type */
typedef bool (__stdcall *t_unit_request_proc)(long unit_index, s_unit_request *request);
typedef bool (__stdcall *t_unit_request_update_proc)(long unit_index, long type);
typedef void (__stdcall *t_unit_request_end_proc)(long unit_index, long type);

/* perform starts the action and returns whether it could. While the action is active, update runs each
   tick and returns false when it is over. finished runs when the action comes to its end (unit_action_finish)
   and interrupted when it is cut short (unit_action_interrupt). Only perform is always present. */
struct s_unit_request_definition
{
	t_unit_request_proc perform;
	t_unit_request_update_proc update;
	t_unit_request_end_proc finished;
	t_unit_request_end_proc interrupted;
};

#define UNIT_REQUEST_DEFINITION(perform, update, finished, interrupted) \
	{ (t_unit_request_proc)(perform), (t_unit_request_update_proc)(update), (t_unit_request_end_proc)(finished), \
	(t_unit_request_end_proc)(interrupted) }

/* the handlers, in unit_actions.cpp */
bool __stdcall unit_action_weapon_reload(long unit_index, s_unit_request *request);
bool __stdcall unit_action_weapon_reload_update(long unit_index, long type);
void __stdcall unit_action_weapon_reload_interrupted(long unit_index, long type);
bool __stdcall unit_action_play_weapon_animation(long unit_index, s_unit_request *request);
bool __stdcall unit_grenade_begin_throw(long unit_index, s_unit_request *request);
bool __stdcall unit_action_throw_grenade_update(long unit_index, long type);
void __stdcall unit_action_throw_grenade_interrupted(long unit_index, long type);
bool __stdcall unit_action_weapon_switch(long unit_index, s_unit_request *request);
bool __stdcall unit_action_advance_weapon_change(long unit_index, long type);
void __stdcall unit_action_weapon_switch_interrupted(long unit_index, long type);
void __stdcall unit_action_weapon_switch_finished(long unit_index, long type);
bool __stdcall unit_action_drop_weapon(long unit_index, s_unit_request *request);
bool __stdcall unit_action_pickup_weapon(long unit_index, s_unit_request *request);
bool __stdcall unit_action_trade_weapons(long unit_index, s_unit_request *request);
bool __stdcall unit_action_play_rise(long unit_index, s_unit_request *request);
bool __stdcall unit_action_play_fall(long unit_index, s_unit_request *request);
bool __stdcall unit_action_play_impulse(long unit_index, s_unit_request *request);
bool __stdcall unit_action_melee(long unit_index, s_unit_request *request);
bool __stdcall unit_action_melee_attack(long unit_index, s_unit_request *request);
bool __stdcall unit_action_melee_attack_update(long unit_index, long type);
void __stdcall unit_action_melee_attack_interrupted(long unit_index, long type);
void __stdcall unit_action_finalize_seat_occupancy(long unit_index, long type);
bool __stdcall unit_action_vehicle_entry_update(long unit_index, long type);
bool __stdcall unit_action_vehicle_entry(long unit_index, s_unit_request *request);
bool __stdcall unit_action_vehicle_exit(long unit_index, s_unit_request *request);
void __stdcall unit_action_complete_dismount(long unit_index, long type);
bool __stdcall unit_action_vehicle_exit_immediate(long unit_index, s_unit_request *request);
bool __stdcall unit_action_vehicle_exit_update(long unit_index, long type);
bool __stdcall unit_action_vehicle_board(long unit_index, s_unit_request *request);
void __stdcall unit_action_complete_boarding_transfer(long unit_index, long type);
bool __stdcall unit_action_vehicle_board_update(long unit_index, long type);
bool __stdcall unit_action_vehicle_ejection(long unit_index, s_unit_request *request);
void __stdcall unit_action_finish_forced_dismount(long unit_index, long type);
bool __stdcall unit_action_vehicle_ejection_update(long unit_index, long type);
bool __stdcall unit_action_vehicle_flip(long unit_index, s_unit_request *request);
bool __stdcall unit_action_enter_vertical_movement(long unit_index, s_unit_request *request);
void __stdcall unit_action_vertical_entry_finished(long unit_index, long type);
bool __stdcall unit_action_exit_vertical_movement(long unit_index, s_unit_request *request);
bool __stdcall unit_action_take_cover(long unit_index, s_unit_request *request);
bool __stdcall unit_action_peek_from_cover(long unit_index, s_unit_request *request);
bool __stdcall unit_action_play_named_pose(long unit_index, s_unit_request *request);
bool __stdcall unit_action_exit_pose(long unit_index, s_unit_request *request);
void __stdcall unit_action_pose_exit_finished(long unit_index, long type);
bool __stdcall unit_action_resume_flight(long unit_index, s_unit_request *request);
void __stdcall unit_action_resume_flight_finished(long unit_index, long type);
bool __stdcall unit_action_smash_obstacle(long unit_index, s_unit_request *request);
bool __stdcall unit_action_smash_obstacle_update(long unit_index, long type);
bool __stdcall unit_action_vault_obstacle(long unit_index, s_unit_request *request);
bool __stdcall unit_action_climb_onto_obstacle(long unit_index, s_unit_request *request);
bool __stdcall unit_action_takeoff(long unit_index, s_unit_request *request);
void __stdcall unit_action_enable_hover_after_takeoff(long unit_index, long type);
bool __stdcall unit_action_land(long unit_index, s_unit_request *request);
void __stdcall unit_action_restore_walking_after_flight(long unit_index, long type);
bool __stdcall unit_action_set_perch_pose(long unit_index, s_unit_request *request);
bool __stdcall unit_action_leap_from_pose(long unit_index, s_unit_request *request);
void __stdcall unit_action_leap_on_exit(long unit_index, long type);
bool __stdcall unit_action_prepare_jump(long unit_index, s_unit_request *request);
void __stdcall unit_action_jump_preparation_finished(long unit_index, long type);
bool __stdcall unit_action_ledge_hoist(long unit_index, s_unit_request *request);
bool __stdcall unit_action_ledge_hoist_update(long unit_index, long type);
bool __stdcall unit_action_begin_squad_spawn(long unit_index, s_unit_request *request);
bool __stdcall unit_action_squad_spawn_update(long unit_index, long type);
bool __stdcall unit_action_start_flinch(long unit_index, s_unit_request *request);
bool __stdcall unit_action_resolve_weapon_loss(long unit_index, long type);
bool __stdcall unit_action_melee_flurry(long unit_index, s_unit_request *request);
bool __stdcall unit_action_plant_weapon(long unit_index, s_unit_request *request);
bool __stdcall unit_action_plant_weapon_update(long unit_index, long type);
void __stdcall unit_action_plant_weapon_finished(long unit_index, long type);

/* An empty handler. In the original it shares its code with other empty functions of two arguments. */
static void __stdcall unit_request_ignore(long unit_index, long type)
{
}

s_unit_request_definition g_unit_request_weapon_reload = UNIT_REQUEST_DEFINITION(unit_action_weapon_reload, unit_action_weapon_reload_update, 0, unit_action_weapon_reload_interrupted);
s_unit_request_definition g_unit_request_weapon_animation = UNIT_REQUEST_DEFINITION(unit_action_play_weapon_animation, 0, 0, 0);
s_unit_request_definition g_unit_request_weapon_switch = UNIT_REQUEST_DEFINITION(unit_action_weapon_switch, unit_action_advance_weapon_change, unit_action_weapon_switch_finished, unit_action_weapon_switch_interrupted);
s_unit_request_definition g_unit_request_drop_weapon = UNIT_REQUEST_DEFINITION(unit_action_drop_weapon, 0, 0, 0);
s_unit_request_definition g_unit_request_pickup_weapon = UNIT_REQUEST_DEFINITION(unit_action_pickup_weapon, 0, 0, 0);
s_unit_request_definition g_unit_request_trade_weapons = UNIT_REQUEST_DEFINITION(unit_action_trade_weapons, 0, 0, 0);
s_unit_request_definition g_unit_request_throw_grenade = UNIT_REQUEST_DEFINITION(unit_grenade_begin_throw, unit_action_throw_grenade_update, 0, unit_action_throw_grenade_interrupted);
s_unit_request_definition g_unit_request_play_rise = UNIT_REQUEST_DEFINITION(unit_action_play_rise, 0, 0, 0);
s_unit_request_definition g_unit_request_play_fall = UNIT_REQUEST_DEFINITION(unit_action_play_fall, 0, 0, 0);
s_unit_request_definition g_unit_request_play_impulse = UNIT_REQUEST_DEFINITION(unit_action_play_impulse, 0, 0, 0);
s_unit_request_definition g_unit_request_melee = UNIT_REQUEST_DEFINITION(unit_action_melee, 0, 0, 0);
s_unit_request_definition g_unit_request_melee_attack = UNIT_REQUEST_DEFINITION(unit_action_melee_attack, unit_action_melee_attack_update, 0, unit_action_melee_attack_interrupted);
s_unit_request_definition g_unit_request_vehicle_entry = UNIT_REQUEST_DEFINITION(unit_action_vehicle_entry, unit_action_vehicle_entry_update, unit_action_finalize_seat_occupancy, 0);
s_unit_request_definition g_unit_request_vehicle_exit = UNIT_REQUEST_DEFINITION(unit_action_vehicle_exit, unit_action_vehicle_exit_update, unit_action_complete_dismount, 0);
s_unit_request_definition g_unit_request_vehicle_exit_immediate = UNIT_REQUEST_DEFINITION(unit_action_vehicle_exit_immediate, 0, 0, 0);
s_unit_request_definition g_unit_request_vehicle_board = UNIT_REQUEST_DEFINITION(unit_action_vehicle_board, unit_action_vehicle_board_update, unit_action_complete_boarding_transfer, 0);
s_unit_request_definition g_unit_request_vehicle_ejection = UNIT_REQUEST_DEFINITION(unit_action_vehicle_ejection, unit_action_vehicle_ejection_update, unit_action_finish_forced_dismount, unit_request_ignore);
s_unit_request_definition g_unit_request_vehicle_flip = UNIT_REQUEST_DEFINITION(unit_action_vehicle_flip, 0, 0, 0);
s_unit_request_definition g_unit_request_enter_vertical = UNIT_REQUEST_DEFINITION(unit_action_enter_vertical_movement, 0, unit_action_vertical_entry_finished, 0);
s_unit_request_definition g_unit_request_exit_vertical = UNIT_REQUEST_DEFINITION(unit_action_exit_vertical_movement, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_unit_request_take_cover = UNIT_REQUEST_DEFINITION(unit_action_take_cover, 0, 0, 0);
s_unit_request_definition g_unit_request_peek_from_cover = UNIT_REQUEST_DEFINITION(unit_action_peek_from_cover, 0, 0, 0);
s_unit_request_definition g_unit_request_play_named_pose = UNIT_REQUEST_DEFINITION(unit_action_play_named_pose, 0, 0, 0);
s_unit_request_definition g_unit_request_exit_pose = UNIT_REQUEST_DEFINITION(unit_action_exit_pose, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_unit_request_resume_flight = UNIT_REQUEST_DEFINITION(unit_action_resume_flight, 0, unit_action_resume_flight_finished, 0);
s_unit_request_definition g_unit_request_smash_obstacle = UNIT_REQUEST_DEFINITION(unit_action_smash_obstacle, unit_action_smash_obstacle_update, 0, 0);
s_unit_request_definition g_unit_request_vault_obstacle = UNIT_REQUEST_DEFINITION(unit_action_vault_obstacle, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_unit_request_climb_obstacle = UNIT_REQUEST_DEFINITION(unit_action_climb_onto_obstacle, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_unit_request_takeoff = UNIT_REQUEST_DEFINITION(unit_action_takeoff, 0, unit_action_enable_hover_after_takeoff, 0);
s_unit_request_definition g_unit_request_perch_pose = UNIT_REQUEST_DEFINITION(unit_action_set_perch_pose, 0, 0, 0);
s_unit_request_definition g_unit_request_leap_from_pose = UNIT_REQUEST_DEFINITION(unit_action_leap_from_pose, 0, unit_action_leap_on_exit, 0);
s_unit_request_definition g_unit_request_land = UNIT_REQUEST_DEFINITION(unit_action_land, 0, unit_action_restore_walking_after_flight, 0);
s_unit_request_definition g_unit_request_prepare_jump = UNIT_REQUEST_DEFINITION(unit_action_prepare_jump, 0, unit_action_jump_preparation_finished, 0);
s_unit_request_definition g_unit_request_ledge_hoist = UNIT_REQUEST_DEFINITION(unit_action_ledge_hoist, unit_action_ledge_hoist_update, 0, 0);
s_unit_request_definition g_unit_request_squad_spawn = UNIT_REQUEST_DEFINITION(unit_action_begin_squad_spawn, unit_action_squad_spawn_update, 0, 0);
s_unit_request_definition g_unit_request_flinch = UNIT_REQUEST_DEFINITION(unit_action_start_flinch, unit_action_resolve_weapon_loss, 0, 0);
s_unit_request_definition g_unit_request_melee_flurry = UNIT_REQUEST_DEFINITION(unit_action_melee_flurry, 0, 0, 0);
s_unit_request_definition g_unit_request_plant_weapon = UNIT_REQUEST_DEFINITION(unit_action_plant_weapon, unit_action_plant_weapon_update, unit_action_plant_weapon_finished, 0);

/* The definition of each request type. Types 0 to 9 and 54 to 56 are for the weapon in the unit's first hand,
   10 to 19 and 57 to 59 for the one in its second hand. */
s_unit_request_definition *g_unit_request_definition_table[60] =
{
	&g_unit_request_weapon_reload, &g_unit_request_weapon_reload, &g_unit_request_weapon_animation, &g_unit_request_weapon_animation, &g_unit_request_weapon_animation, &g_unit_request_weapon_animation,
	&g_unit_request_weapon_animation, &g_unit_request_weapon_animation, &g_unit_request_weapon_switch, &g_unit_request_drop_weapon, &g_unit_request_weapon_reload, &g_unit_request_weapon_reload,
	&g_unit_request_weapon_animation, &g_unit_request_weapon_animation, &g_unit_request_weapon_animation, &g_unit_request_weapon_animation, &g_unit_request_weapon_animation, &g_unit_request_weapon_animation,
	&g_unit_request_weapon_switch, &g_unit_request_drop_weapon, &g_unit_request_pickup_weapon, &g_unit_request_trade_weapons, &g_unit_request_throw_grenade, &g_unit_request_play_rise,
	&g_unit_request_play_fall, &g_unit_request_play_impulse, &g_unit_request_melee, &g_unit_request_melee_attack, &g_unit_request_vehicle_entry, &g_unit_request_vehicle_exit,
	&g_unit_request_vehicle_exit_immediate, &g_unit_request_vehicle_board, &g_unit_request_vehicle_ejection, &g_unit_request_vehicle_flip, &g_unit_request_enter_vertical, &g_unit_request_exit_vertical,
	&g_unit_request_take_cover, &g_unit_request_peek_from_cover, &g_unit_request_play_named_pose, &g_unit_request_exit_pose, &g_unit_request_resume_flight, &g_unit_request_smash_obstacle,
	&g_unit_request_vault_obstacle, &g_unit_request_climb_obstacle, &g_unit_request_takeoff, &g_unit_request_perch_pose, &g_unit_request_leap_from_pose, &g_unit_request_land,
	&g_unit_request_prepare_jump, &g_unit_request_ledge_hoist, &g_unit_request_squad_spawn, &g_unit_request_flinch, &g_unit_request_melee_flurry, &g_unit_request_plant_weapon,
	&g_unit_request_weapon_animation, &g_unit_request_weapon_animation, &g_unit_request_weapon_animation, &g_unit_request_weapon_animation, &g_unit_request_weapon_animation, &g_unit_request_weapon_animation
};

void object_wake_with_parents(long object_index);
void player_request_record_unit_action(long player_index, long type, byte result);

// Wakes the unit and performs the request; returns whether it could. If a local player controls the unit, the
// request and its result go into that player's history.
// @retail 0xe6900
bool unit_request_dispatch(long unit_index, s_unit_request *request)
{
	s_unit_request_definition *definition = g_unit_request_definition_table[request->type];
	bool result;

	object_wake_with_parents(unit_index);
	result = definition->perform(unit_index, request);

	if (unit_index != NONE)
	{
		s_slot_object_view *unit = object_get(unit_index);

		if (unit->player_index != NONE)
			player_request_record_unit_action(unit->player_index, request->type, result);
	}

	return result;
}
