// @flags /O2 /Gr
/* UNIT_REQUEST_DISPATCH.CPP: sending a request to a unit (an outside function lane A's
   AI script functions need; its callers are in many regions) */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"

/* a unit request type's handlers (0x467564..0x4677b4, 0x10 bytes each, in
   0xe7280..0xedf60): the first performs the request */
typedef bool (__stdcall *t_unit_request_proc)(long unit_index, s_unit_request *request);
typedef bool (__stdcall *t_unit_request_update_proc)(long unit_index, long type);
typedef void (__stdcall *t_unit_request_end_proc)(long unit_index, long type);

/* perform, update (each tick), finished and interrupted (the last three
   take the request type) */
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

/* the callbacks (stubs in src/stubs/lane_i.cpp) */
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

/* folded in retail with the other empty callbacks of two arguments */
static void __stdcall unit_request_ignore(long unit_index, long type)
{
}

s_unit_request_definition g_467564 = UNIT_REQUEST_DEFINITION(unit_action_weapon_reload, unit_action_weapon_reload_update, 0, unit_action_weapon_reload_interrupted);
s_unit_request_definition g_467574 = UNIT_REQUEST_DEFINITION(unit_action_play_weapon_animation, 0, 0, 0);
s_unit_request_definition g_467584 = UNIT_REQUEST_DEFINITION(unit_action_weapon_switch, unit_action_advance_weapon_change, unit_action_weapon_switch_finished, unit_action_weapon_switch_interrupted);
s_unit_request_definition g_467594 = UNIT_REQUEST_DEFINITION(unit_action_drop_weapon, 0, 0, 0);
s_unit_request_definition g_4675a4 = UNIT_REQUEST_DEFINITION(unit_action_pickup_weapon, 0, 0, 0);
s_unit_request_definition g_4675b4 = UNIT_REQUEST_DEFINITION(unit_action_trade_weapons, 0, 0, 0);
s_unit_request_definition g_4675c4 = UNIT_REQUEST_DEFINITION(unit_grenade_begin_throw, unit_action_throw_grenade_update, 0, unit_action_throw_grenade_interrupted);
s_unit_request_definition g_4675d4 = UNIT_REQUEST_DEFINITION(unit_action_play_rise, 0, 0, 0);
s_unit_request_definition g_4675e4 = UNIT_REQUEST_DEFINITION(unit_action_play_fall, 0, 0, 0);
s_unit_request_definition g_4675f4 = UNIT_REQUEST_DEFINITION(unit_action_play_impulse, 0, 0, 0);
s_unit_request_definition g_467604 = UNIT_REQUEST_DEFINITION(unit_action_melee, 0, 0, 0);
s_unit_request_definition g_467614 = UNIT_REQUEST_DEFINITION(unit_action_melee_attack, unit_action_melee_attack_update, 0, unit_action_melee_attack_interrupted);
s_unit_request_definition g_467624 = UNIT_REQUEST_DEFINITION(unit_action_vehicle_entry, unit_action_vehicle_entry_update, unit_action_finalize_seat_occupancy, 0);
s_unit_request_definition g_467634 = UNIT_REQUEST_DEFINITION(unit_action_vehicle_exit, unit_action_vehicle_exit_update, unit_action_complete_dismount, 0);
s_unit_request_definition g_467644 = UNIT_REQUEST_DEFINITION(unit_action_vehicle_exit_immediate, 0, 0, 0);
s_unit_request_definition g_467654 = UNIT_REQUEST_DEFINITION(unit_action_vehicle_board, unit_action_vehicle_board_update, unit_action_complete_boarding_transfer, 0);
s_unit_request_definition g_467664 = UNIT_REQUEST_DEFINITION(unit_action_vehicle_ejection, unit_action_vehicle_ejection_update, unit_action_finish_forced_dismount, unit_request_ignore);
s_unit_request_definition g_467674 = UNIT_REQUEST_DEFINITION(unit_action_vehicle_flip, 0, 0, 0);
s_unit_request_definition g_467684 = UNIT_REQUEST_DEFINITION(unit_action_enter_vertical_movement, 0, unit_action_vertical_entry_finished, 0);
s_unit_request_definition g_467694 = UNIT_REQUEST_DEFINITION(unit_action_exit_vertical_movement, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_4676a4 = UNIT_REQUEST_DEFINITION(unit_action_take_cover, 0, 0, 0);
s_unit_request_definition g_4676b4 = UNIT_REQUEST_DEFINITION(unit_action_peek_from_cover, 0, 0, 0);
s_unit_request_definition g_4676c4 = UNIT_REQUEST_DEFINITION(unit_action_play_named_pose, 0, 0, 0);
s_unit_request_definition g_4676d4 = UNIT_REQUEST_DEFINITION(unit_action_exit_pose, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_4676e4 = UNIT_REQUEST_DEFINITION(unit_action_resume_flight, 0, unit_action_resume_flight_finished, 0);
s_unit_request_definition g_4676f4 = UNIT_REQUEST_DEFINITION(unit_action_smash_obstacle, unit_action_smash_obstacle_update, 0, 0);
s_unit_request_definition g_467704 = UNIT_REQUEST_DEFINITION(unit_action_vault_obstacle, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_467714 = UNIT_REQUEST_DEFINITION(unit_action_climb_onto_obstacle, 0, unit_action_pose_exit_finished, 0);
s_unit_request_definition g_467724 = UNIT_REQUEST_DEFINITION(unit_action_takeoff, 0, unit_action_enable_hover_after_takeoff, 0);
s_unit_request_definition g_467734 = UNIT_REQUEST_DEFINITION(unit_action_set_perch_pose, 0, 0, 0);
s_unit_request_definition g_467744 = UNIT_REQUEST_DEFINITION(unit_action_leap_from_pose, 0, unit_action_leap_on_exit, 0);
s_unit_request_definition g_467754 = UNIT_REQUEST_DEFINITION(unit_action_land, 0, unit_action_restore_walking_after_flight, 0);
s_unit_request_definition g_467764 = UNIT_REQUEST_DEFINITION(unit_action_prepare_jump, 0, unit_action_jump_preparation_finished, 0);
s_unit_request_definition g_467774 = UNIT_REQUEST_DEFINITION(unit_action_ledge_hoist, unit_action_ledge_hoist_update, 0, 0);
s_unit_request_definition g_467784 = UNIT_REQUEST_DEFINITION(unit_action_begin_squad_spawn, unit_action_squad_spawn_update, 0, 0);
s_unit_request_definition g_467794 = UNIT_REQUEST_DEFINITION(unit_action_start_flinch, unit_action_resolve_weapon_loss, 0, 0);
s_unit_request_definition g_4677a4 = UNIT_REQUEST_DEFINITION(unit_action_melee_flurry, 0, 0, 0);
s_unit_request_definition g_4677b4 = UNIT_REQUEST_DEFINITION(unit_action_plant_weapon, unit_action_plant_weapon_update, unit_action_plant_weapon_finished, 0);

/* the definition of each request type (60 types, in .data) */
s_unit_request_definition *g_4677c8[60] =
{
	&g_467564, &g_467564, &g_467574, &g_467574, &g_467574, &g_467574,
	&g_467574, &g_467574, &g_467584, &g_467594, &g_467564, &g_467564,
	&g_467574, &g_467574, &g_467574, &g_467574, &g_467574, &g_467574,
	&g_467584, &g_467594, &g_4675a4, &g_4675b4, &g_4675c4, &g_4675d4,
	&g_4675e4, &g_4675f4, &g_467604, &g_467614, &g_467624, &g_467634,
	&g_467644, &g_467654, &g_467664, &g_467674, &g_467684, &g_467694,
	&g_4676a4, &g_4676b4, &g_4676c4, &g_4676d4, &g_4676e4, &g_4676f4,
	&g_467704, &g_467714, &g_467724, &g_467734, &g_467744, &g_467754,
	&g_467764, &g_467774, &g_467784, &g_467794, &g_4677a4, &g_4677b4,
	&g_467574, &g_467574, &g_467574, &g_467574, &g_467574, &g_467574
};

void object_wake_with_parents(long object_index);
void player_request_record_unit_action(long player_index, long type, byte result);

// Runs the callback for the requested action and records the result for the local player.
// @retail 0xe6900
bool unit_request_dispatch(long unit_index, s_unit_request *request)
{
	s_unit_request_definition *definition = g_4677c8[request->type];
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
