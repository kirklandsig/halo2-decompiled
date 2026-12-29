/* Declares the records behind a unit's actions and the function that advances the actions each tick.
   s_unit_request_definition holds the handlers that start, update, finish and interrupt one type of action.
   The handlers are in unit_actions.cpp except for the empty ejection interruption handler in unit_request_dispatch.cpp.
   s_unit_actions keeps the state they need between ticks, from the grenade in the unit's hand
   to the timing of a melee blow or a rider leaving a seat.
   s_unit_action_grenade describes one grenade type of the globals tag. */

#ifndef UNIT_REQUEST_TICKS_H
#define UNIT_REQUEST_TICKS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "unit_request_dispatch.h"

enum e_grenade_throw_state
{
	_grenade_idle,
	_grenade_waiting,
	_grenade_in_hand,
	_grenade_released /* Also used when the projectile could not be created. */
};

struct s_unit_request;

typedef bool (__stdcall *t_unit_request_proc)(long unit_index, s_unit_request *request);
typedef bool (__stdcall *t_unit_request_update_proc)(long unit_index, long type);
typedef void (__stdcall *t_unit_request_end_proc)(long unit_index, long type);

/* The handlers of one type of request. Only perform is required. The dispatcher returns its result unchanged.
   An active action's update can clear it by returning false without calling finished. unit_action_finish calls
   finished and unit_action_interrupt calls interrupted if present, even if the action is already inactive. */
struct s_unit_request_definition
{
	t_unit_request_proc perform;
	t_unit_request_update_proc update;
	t_unit_request_end_proc finished;
	t_unit_request_end_proc interrupted;
};

/* One grenade type in the globals tag. The inventory pickup and thrown projectile use different tags. */
struct s_unit_action_grenade
{
	short maximum_count;
	byte unknown02[6];
	long throw_effect_index;
	byte unknown0c[0x20 - 0xc];
	long pickup_tag_index; /* The item that a dropped grenade becomes. An animated throw also requests its load. */
	byte unknown24[4];
	long projectile_tag_index; /* The grenade that a throw puts in the unit's hand. */
};

CHECK_OFFSET(s_unit_action_grenade, maximum_count, 0);
CHECK_SIZE(s_unit_action_grenade, 0x2c);
CHECK_OFFSET(s_unit_action_grenade, throw_effect_index, 8);
CHECK_OFFSET(s_unit_action_grenade, pickup_tag_index, 0x20);
CHECK_OFFSET(s_unit_action_grenade, projectile_tag_index, 0x28);

/* What a unit remembers about its actions from tick to tick. The block lies at actions_offset in the unit.
   All times are in game ticks. */
struct s_unit_actions
{
	long flags; /* k_exit_hurried and k_ejection_request_death in unit_actions.cpp */
	dword active[(k_unit_request_count + k_unit_request_bit_mask) / k_unit_requests_per_word];

	char grenade_state; /* e_grenade_throw_state */
	bool grenade_is_only_shown; /* The throw shows a grenade without spending one. The release discards that grenade. */
	char grenade_elapsed_ticks; /* since the throw began */
	char grenade_release_ticks; /* Animation event tick, or zero if absent. An uninterrupted animated throw releases no earlier than tick 3. */
	long grenade_projectile_index; /* NONE without a projectile in hand. */
	short grenade_type;

	char smash_direction; /* _smash_ahead, _smash_left or _smash_right (unit_requests.h) */
	byte unknown17;
	long smash_target_index; /* Object index of the obstacle. NONE ends the action without a blow. */
	short smash_ticks; /* Ticks until the blow. */
	short revival_hold_ticks;
	vector3f leap_target; /* Copied as a vector. The leap uses this destination point to find the minimum launch speed
	                       and then the launch direction. */

	long melee_name; /* Strike animation or NONE. */
	byte suppress_melee_hit_damage; /* A replicated strike still plays its impact. */
	char melee_damage_scale; /* Read unsigned, 0xff for full damage. */
	char melee_elapsed_ticks; /* since the attack began */
	char melee_damage_ticks; /* Tick of the blow, or NONE. */
	char melee_next_attack_ticks; /* Earliest next attack, or NONE. */
	char melee_duration_ticks; /* the animation length or the timeout for a lunge */

	short pose_mode; /* e_unit_pose */

	short squad_spawn_ticks; /* Ticks until the squad member emerges, or NONE before timing starts. */
	short squad_index;
	short squad_starting_location_index;

	short flinch_ticks; /* Ticks until the flinch checks for weapon loss. */
	bool weapon_deployment_attempted; /* Set even if creation failed. */
};

CHECK_SIZE(s_unit_actions, 0x44);
CHECK_OFFSET(s_unit_actions, active, 4);
CHECK_OFFSET(s_unit_actions, grenade_state, 0xc);
CHECK_OFFSET(s_unit_actions, suppress_melee_hit_damage, 0x30);
CHECK_OFFSET(s_unit_actions, pose_mode, 0x36);

#define UNIT_ACTIONS_GET(unit) ((s_unit_actions *)((byte *)(unit) + (unit)->actions_offset))

/* Advance the unit's active requests by one tick and return true if any update asks for another tick.
   Visit requests in number order and check each bit after earlier handlers have run.
   A false update clears its bit without calling finished. Active requests without an update handler
   stay set and do not count. */
bool __stdcall unit_action_advance_active_requests(long unit_index);

#endif
