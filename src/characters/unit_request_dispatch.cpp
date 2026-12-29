// @flags /O2 /Gr
// Starts the actions of units, such as reloads, melee attacks and seat entries. unit_request_dispatch,
// at the end, finds a request's handlers in g_unit_request_definition_table and calls the one that starts it.
// unit_action_advance_active_requests runs the updates on later ticks.
// An action can have separate handlers for finishing normally and being interrupted.

#include "globals.h"
#include "unit_record.h"
#include "unit_requests.h"
#include "unit_request_ticks.h"
#include "unit_actions.h"
#include "simulation_entity_create.h"
#include "player_hints.h"

#define UNIT_REQUEST_DEFINITION(perform, update, finished, interrupted) \
	{ (t_unit_request_proc)(perform), (t_unit_request_update_proc)(update), (t_unit_request_end_proc)(finished), \
	(t_unit_request_end_proc)(interrupted) }

// Does nothing, so that an interrupted ejection leaves the rider in the seat.
// Only a completed ejection forces the rider out.
static void __stdcall unit_request_ignore(long unit_index, long type)
{
}

// Weapons and grenades
s_unit_request_definition g_unit_request_weapon_reload =
	UNIT_REQUEST_DEFINITION(unit_action_weapon_reload, unit_action_weapon_reload_update, 0,
		unit_action_weapon_reload_interrupted);
s_unit_request_definition g_unit_request_weapon_animation =
	UNIT_REQUEST_DEFINITION(unit_action_play_weapon_animation, 0, 0, 0);
s_unit_request_definition g_unit_request_weapon_switch =
	UNIT_REQUEST_DEFINITION(unit_action_weapon_switch, unit_action_advance_weapon_change,
		unit_action_weapon_switch_finished, unit_action_weapon_switch_interrupted);
s_unit_request_definition g_unit_request_drop_weapon =
	UNIT_REQUEST_DEFINITION(unit_action_drop_weapon, 0, 0, 0);
s_unit_request_definition g_unit_request_pickup_weapon =
	UNIT_REQUEST_DEFINITION(unit_action_pickup_weapon, 0, 0, 0);
s_unit_request_definition g_unit_request_trade_weapons =
	UNIT_REQUEST_DEFINITION(unit_action_trade_weapons, 0, 0, 0);
s_unit_request_definition g_unit_request_throw_grenade =
	UNIT_REQUEST_DEFINITION(unit_grenade_begin_throw, unit_action_throw_grenade_update, 0, unit_action_throw_grenade_interrupted);

// Object animations and melee
s_unit_request_definition g_unit_request_open =
	UNIT_REQUEST_DEFINITION(unit_action_begin_opening, 0, 0, 0);
s_unit_request_definition g_unit_request_close =
	UNIT_REQUEST_DEFINITION(unit_action_begin_closing, 0, 0, 0);
s_unit_request_definition g_unit_request_play_impulse =
	UNIT_REQUEST_DEFINITION(unit_action_play_impulse, 0, 0, 0);
s_unit_request_definition g_unit_request_melee =
	UNIT_REQUEST_DEFINITION(unit_action_melee, 0, 0, 0);
s_unit_request_definition g_unit_request_melee_attack =
	UNIT_REQUEST_DEFINITION(unit_action_melee_attack, unit_action_melee_attack_update, 0, unit_action_melee_attack_interrupted);

// Vehicle seats and recovery
s_unit_request_definition g_unit_request_vehicle_entry =
	UNIT_REQUEST_DEFINITION(unit_action_vehicle_entry, unit_action_vehicle_entry_update, unit_action_finalize_seat_occupancy, 0);
s_unit_request_definition g_unit_request_vehicle_exit =
	UNIT_REQUEST_DEFINITION(unit_action_vehicle_exit, unit_action_vehicle_exit_update, unit_action_complete_dismount, 0);
s_unit_request_definition g_unit_request_vehicle_exit_immediate =
	UNIT_REQUEST_DEFINITION(unit_action_vehicle_exit_immediate, 0, 0, 0);
s_unit_request_definition g_unit_request_vehicle_board =
	UNIT_REQUEST_DEFINITION(unit_action_vehicle_board, unit_action_vehicle_board_update,
		unit_action_complete_boarding_transfer, 0);
s_unit_request_definition g_unit_request_vehicle_ejection =
	UNIT_REQUEST_DEFINITION(unit_action_vehicle_ejection, unit_action_vehicle_ejection_update,
		unit_action_finish_forced_dismount, unit_request_ignore);
s_unit_request_definition g_unit_request_vehicle_flip =
	UNIT_REQUEST_DEFINITION(unit_action_vehicle_flip, 0, 0, 0);

// Movement and poses
s_unit_request_definition g_unit_request_enter_vertical =
	UNIT_REQUEST_DEFINITION(unit_action_enter_vertical_movement, 0, unit_action_vertical_entry_finished, 0);
s_unit_request_definition g_unit_request_exit_vertical =
	UNIT_REQUEST_DEFINITION(unit_action_exit_vertical_movement, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_unit_request_take_cover =
	UNIT_REQUEST_DEFINITION(unit_action_take_cover, 0, 0, 0);
s_unit_request_definition g_unit_request_peek_from_cover =
	UNIT_REQUEST_DEFINITION(unit_action_peek_from_cover, 0, 0, 0);
s_unit_request_definition g_unit_request_play_named_pose =
	UNIT_REQUEST_DEFINITION(unit_action_play_named_pose, 0, 0, 0);
s_unit_request_definition g_unit_request_exit_pose =
	UNIT_REQUEST_DEFINITION(unit_action_exit_pose, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_unit_request_resume_flight =
	UNIT_REQUEST_DEFINITION(unit_action_resume_flight, 0, unit_action_resume_flight_finished, 0);
s_unit_request_definition g_unit_request_smash_obstacle =
	UNIT_REQUEST_DEFINITION(unit_action_smash_obstacle, unit_action_smash_obstacle_update, 0, 0);
s_unit_request_definition g_unit_request_vault_obstacle =
	UNIT_REQUEST_DEFINITION(unit_action_vault_obstacle, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_unit_request_climb_obstacle =
	UNIT_REQUEST_DEFINITION(unit_action_climb_onto_obstacle, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_unit_request_takeoff =
	UNIT_REQUEST_DEFINITION(unit_action_takeoff, 0, unit_action_enable_hover_after_takeoff, 0);
s_unit_request_definition g_unit_request_perch_pose =
	UNIT_REQUEST_DEFINITION(unit_action_set_perch_pose, 0, 0, 0);
s_unit_request_definition g_unit_request_leap_from_pose =
	UNIT_REQUEST_DEFINITION(unit_action_leap_from_pose, 0, unit_action_leap_on_exit, 0);
s_unit_request_definition g_unit_request_land =
	UNIT_REQUEST_DEFINITION(unit_action_land, 0, unit_action_restore_walking_after_flight, 0);
s_unit_request_definition g_unit_request_prepare_jump =
	UNIT_REQUEST_DEFINITION(unit_action_prepare_jump, 0, unit_action_jump_preparation_finished, 0);

// Revival, spawning and weapon loss
s_unit_request_definition g_unit_request_revival_hold =
	UNIT_REQUEST_DEFINITION(unit_action_revival_hold, unit_action_revival_hold_update, 0, 0);
s_unit_request_definition g_unit_request_squad_spawn =
	UNIT_REQUEST_DEFINITION(unit_action_begin_squad_spawn, unit_action_squad_spawn_update, 0, 0);
s_unit_request_definition g_unit_request_flinch =
	UNIT_REQUEST_DEFINITION(unit_action_start_flinch, unit_action_resolve_weapon_loss, 0, 0);
s_unit_request_definition g_unit_request_melee_flurry =
	UNIT_REQUEST_DEFINITION(unit_action_melee_flurry, 0, 0, 0);
s_unit_request_definition g_unit_request_plant_weapon =
	UNIT_REQUEST_DEFINITION(unit_action_plant_weapon, unit_action_plant_weapon_update, unit_action_plant_weapon_finished, 0);

// The values of e_unit_request_type index this table. Each index also selects a bit in s_unit_actions::active.
// Each hand has its own requests. The 0 and 1 select a magazine for reload and chamber,
// a barrel for fire and a trigger for charge.
s_unit_request_definition *g_unit_request_definition_table[k_unit_request_count] =
{
	&g_unit_request_weapon_reload, // reload 0
	&g_unit_request_weapon_reload, // reload 1
	&g_unit_request_weapon_animation, // fire 0
	&g_unit_request_weapon_animation, // fire 1
	&g_unit_request_weapon_animation, // chamber 0
	&g_unit_request_weapon_animation, // chamber 1
	&g_unit_request_weapon_animation, // charge 0
	&g_unit_request_weapon_animation, // charge 1
	&g_unit_request_weapon_switch,
	&g_unit_request_drop_weapon,

	&g_unit_request_weapon_reload, // offhand reload 0
	&g_unit_request_weapon_reload, // offhand reload 1
	&g_unit_request_weapon_animation, // offhand fire 0
	&g_unit_request_weapon_animation, // offhand fire 1
	&g_unit_request_weapon_animation, // offhand chamber 0
	&g_unit_request_weapon_animation, // offhand chamber 1
	&g_unit_request_weapon_animation, // offhand charge 0
	&g_unit_request_weapon_animation, // offhand charge 1
	&g_unit_request_weapon_switch, // offhand weapon switch
	&g_unit_request_drop_weapon, // offhand drop weapon

	&g_unit_request_pickup_weapon,
	&g_unit_request_trade_weapons,
	&g_unit_request_throw_grenade,
	&g_unit_request_open,
	&g_unit_request_close,
	&g_unit_request_play_impulse,
	&g_unit_request_melee,
	&g_unit_request_melee_attack,

	&g_unit_request_vehicle_entry,
	&g_unit_request_vehicle_exit,
	&g_unit_request_vehicle_exit_immediate,
	&g_unit_request_vehicle_board,
	&g_unit_request_vehicle_ejection,
	&g_unit_request_vehicle_flip,

	&g_unit_request_enter_vertical,
	&g_unit_request_exit_vertical,
	&g_unit_request_take_cover,
	&g_unit_request_peek_from_cover,
	&g_unit_request_play_named_pose,
	&g_unit_request_exit_pose,
	&g_unit_request_resume_flight,
	&g_unit_request_smash_obstacle,
	&g_unit_request_vault_obstacle,
	&g_unit_request_climb_obstacle,
	&g_unit_request_takeoff,
	&g_unit_request_perch_pose,
	&g_unit_request_leap_from_pose,
	&g_unit_request_land,
	&g_unit_request_prepare_jump,

	&g_unit_request_revival_hold,
	&g_unit_request_squad_spawn,
	&g_unit_request_flinch,
	&g_unit_request_melee_flurry,
	&g_unit_request_plant_weapon,

	&g_unit_request_weapon_animation, // overheat
	&g_unit_request_weapon_animation, // overheated
	&g_unit_request_weapon_animation, // recover
	&g_unit_request_weapon_animation, // offhand overheat
	&g_unit_request_weapon_animation, // offhand overheated
	&g_unit_request_weapon_animation // offhand recover
};

// Wakes the unit and its parents if needed, runs the request handler and returns its result.
// Records both successes and failures for the local player controlling the unit after the request.
// An immediate grenade throw returns false even on release.
// @retail 0xe6900
bool unit_request_dispatch(long unit_index, s_unit_request *request)
{
	s_unit_request_definition *definition = g_unit_request_definition_table[request->type];
	bool accepted;

	object_wake_with_parents(unit_index);
	accepted = definition->perform(unit_index, request);

	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);

		if (unit->controlling_player != NONE)
			player_request_record_unit_action(unit->controlling_player, request->type, accepted);
	}

	return accepted;
}
