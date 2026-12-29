/* Numbers the requests that start a unit's actions, such as a reload, a melee attack or a seat entry.
   Each request number selects its handlers and the bit that keeps the action active between ticks.
   A unit can run several actions at once. e_unit_pose lists the poses that some actions put it in. */

#ifndef UNIT_REQUEST_DISPATCH_H
#define UNIT_REQUEST_DISPATCH_H

/* The primary and offhand weapons have separate requests, including separate overheat recovery.
   The suffix 0 or 1 selects a magazine for reload and chamber, a barrel for fire and a trigger for charge. */
enum e_unit_request_type
{
	_unit_request_reload_0 = 0,
	_unit_request_reload_1 = 1,
	_unit_request_fire_0 = 2,
	_unit_request_fire_1 = 3,
	_unit_request_chamber_0 = 4,
	_unit_request_chamber_1 = 5,
	_unit_request_charge_0 = 6,
	_unit_request_charge_1 = 7,
	_unit_request_weapon_switch = 8,
	_unit_request_drop_weapon = 9,

	_unit_request_offhand_reload_0 = 10,
	_unit_request_offhand_reload_1 = 11,
	_unit_request_offhand_fire_0 = 12,
	_unit_request_offhand_fire_1 = 13,
	_unit_request_offhand_chamber_0 = 14,
	_unit_request_offhand_chamber_1 = 15,
	_unit_request_offhand_charge_0 = 16,
	_unit_request_offhand_charge_1 = 17,
	_unit_request_offhand_weapon_switch = 18,
	_unit_request_offhand_drop_weapon = 19,

	_unit_request_pickup_weapon = 20,
	_unit_request_trade_weapons = 21,
	_unit_request_throw_grenade = 22,

	_unit_request_open = 23,
	_unit_request_close = 24,
	_unit_request_play_impulse = 25,
	_unit_request_melee = 26, /* Animation events deal area damage. */
	_unit_request_melee_attack = 27, /* A timed strike or lunge can lead into another blow. */

	_unit_request_vehicle_entry = 28,
	_unit_request_vehicle_exit = 29,
	_unit_request_vehicle_exit_immediate = 30,
	_unit_request_vehicle_board = 31,
	_unit_request_vehicle_ejection = 32,
	_unit_request_vehicle_flip = 33,

	_unit_request_enter_vertical = 34, /* Starts a climb with climbing physics. climb_obstacle only gets onto an obstacle. */
	_unit_request_exit_vertical = 35, /* Ends that climb. */
	_unit_request_take_cover = 36,
	_unit_request_peek_from_cover = 37,
	_unit_request_play_named_pose = 38,
	_unit_request_exit_pose = 39,
	_unit_request_resume_flight = 40,
	_unit_request_smash_obstacle = 41,
	_unit_request_vault_obstacle = 42,
	_unit_request_climb_obstacle = 43,
	_unit_request_takeoff = 44,
	_unit_request_perch_pose = 45,
	_unit_request_leap_from_pose = 46,
	_unit_request_land = 47,
	_unit_request_prepare_jump = 48,

	_unit_request_revival_hold = 49,
	_unit_request_squad_spawn = 50,
	_unit_request_flinch = 51,
	_unit_request_melee_flurry = 52,
	_unit_request_plant_weapon = 53,

	_unit_request_overheat = 54,
	_unit_request_overheated = 55,
	_unit_request_recover = 56,
	_unit_request_offhand_overheat = 57,
	_unit_request_offhand_overheated = 58,
	_unit_request_offhand_recover = 59,

	k_unit_request_count = 60
};

/* The low five bits select a bit within a 32-bit mask. The remaining bits select the mask. */
enum
{
	k_unit_request_word_shift = 5,
	k_unit_requests_per_word = 1 << k_unit_request_word_shift,
	k_unit_request_bit_mask = k_unit_requests_per_word - 1
};

/* Masks in the two entries of s_unit_actions::active. The second starts at request 32. */
enum e_unit_request_flags
{
	k_unit_request_throw_grenade_flag = 1 << _unit_request_throw_grenade,
	k_unit_request_melee_flag = 1 << _unit_request_melee,
	k_unit_request_melee_attack_flag = 1 << _unit_request_melee_attack,
	k_unit_request_vehicle_entry_flag = 1 << _unit_request_vehicle_entry,
	k_unit_request_vehicle_exit_flag = 1 << _unit_request_vehicle_exit,

	k_unit_request_resume_flight_flag = 1 << (_unit_request_resume_flight - k_unit_requests_per_word),
	k_unit_request_leap_from_pose_flag = 1 << (_unit_request_leap_from_pose - k_unit_requests_per_word),
	k_unit_request_revival_hold_flag = 1 << (_unit_request_revival_hold - k_unit_requests_per_word),
	k_unit_request_squad_spawn_flag = 1 << (_unit_request_squad_spawn - k_unit_requests_per_word),
	k_unit_request_flinch_flag = 1 << (_unit_request_flinch - k_unit_requests_per_word),
	k_unit_request_plant_weapon_flag = 1 << (_unit_request_plant_weapon - k_unit_requests_per_word)
};
/* Bit 31 (_unit_request_vehicle_board) in the first entry of s_unit_actions::active. */
#define k_unit_request_vehicle_board_flag 0x80000000

/* Pose recorded by unit_action_start_positioned_pose until the unit leaves it. */
enum e_unit_pose
{
	_unit_pose_none = 0,
	_unit_pose_climb = 1,
	_unit_pose_vault = 2,
	_unit_pose_takeoff = 3,
	_unit_pose_land = 4,
	_unit_pose_perch = 5,
	_unit_pose_cover = 6,
	_unit_pose_peek = 7
};

struct s_unit_request_definition;

/* Entries may share a handler. The request type still identifies the hand and action. */
extern s_unit_request_definition *g_unit_request_definition_table[k_unit_request_count];

#endif
