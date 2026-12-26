/* Advancing a unit's active requests by one tick. */

#ifndef UNIT_REQUEST_TICKS_H
#define UNIT_REQUEST_TICKS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "unit_request_dispatch.h"

struct s_unit_request;

typedef bool (__stdcall *t_unit_request_proc)(long unit_index, s_unit_request *request);
typedef bool (__stdcall *t_unit_request_update_proc)(long unit_index, long type);
typedef void (__stdcall *t_unit_request_end_proc)(long unit_index, long type);

/* Only perform is required. It returns whether the request succeeds. An active action's update can
   clear it by returning false without calling finished. unit_action_finish calls finished and
   unit_action_interrupt calls interrupted if present, even if the action is already inactive. */
struct s_unit_request_definition
{
	t_unit_request_proc perform;
	t_unit_request_update_proc update;
	t_unit_request_end_proc finished;
	t_unit_request_end_proc interrupted;
};

// Each grenade type supplies a throw effect and the projectile to create in the hand.
struct s_unit_action_grenade
{
	short maximum_count;
	byte unknown02[6];
	long throw_effect_index;
	byte unknown0c[0x20 - 0xc];
	long object_to_load; // The pickup dropped from inventory.
	byte unknown24[4];
	long projectile_tag_index;
};

CHECK_OFFSET(s_unit_action_grenade, maximum_count, 0);
CHECK_SIZE(s_unit_action_grenade, 0x2c);
CHECK_OFFSET(s_unit_action_grenade, throw_effect_index, 8);
CHECK_OFFSET(s_unit_action_grenade, object_to_load, 0x20);
CHECK_OFFSET(s_unit_action_grenade, projectile_tag_index, 0x28);

enum e_grenade_throw_state
{
	_grenade_idle,
	_grenade_waiting,
	_grenade_in_hand,
	_grenade_released
};

// The action block follows the fixed part of a unit. Times are in ticks.
struct s_unit_actions
{
	long flags; /* hurried exit and death on ejection */
	dword active[(k_unit_request_count + k_unit_request_bit_mask) / k_unit_requests_per_word];
	union
	{
		byte grenade_state;
		char grenade_state_code;
	};
	bool grenade_cancelled;
	char grenade_throw_count;
	char grenade_throw_maximum; /* when the grenade leaves the hand */
	long grenade_projectile_index;
	short grenade_type;
	char point_mode; /* direction of the blow */
	byte unknown17;
	long point_target; /* the obstacle */
	short point_ticks; /* until the blow */
	short revival_hold_ticks;
	vector3f leap_target;
	long melee_name;
	byte suppress_melee_hit_damage; // A replicated strike still plays its impact.
	char melee_damage_scale; /* read unsigned, 0xff for the full scale */
	char melee_counter; /* since the attack began */
	char melee_damage_ticks; /* when the blow falls, or NONE */
	char melee_end_ticks; /* when the next attack may start, or NONE */
	char melee_ticks; /* when the attack is over */
	short pose_mode;
	short squad_spawn_ticks; /* until a squad member comes out of the vehicle */
	short squad_index; /* the squad */
	short squad_placement_index; /* the squad's placement */
	short flinch_ticks; /* until the flinch checks for weapon loss */
	bool weapon_planted;
};

CHECK_SIZE(s_unit_actions, 0x44);
CHECK_OFFSET(s_unit_actions, active, 4);
CHECK_OFFSET(s_unit_actions, grenade_state, 0xc);
CHECK_OFFSET(s_unit_actions, suppress_melee_hit_damage, 0x30);
CHECK_OFFSET(s_unit_actions, pose_mode, 0x36);

#define UNIT_ACTIONS_GET(unit) ((s_unit_actions *)((byte *)(unit) + (unit)->actions_offset))

/* Updates each active action and clears those whose update handler returns false. Returns whether any goes
   on. Actions without an update handler stay active here and do not count. */
bool __stdcall unit_action_advance_active_requests(long unit_index);

#endif
