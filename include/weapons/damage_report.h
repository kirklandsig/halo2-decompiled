/* Who gets credit for a hit and how each target reacts. The host sends part of this report to other players. */

#ifndef DAMAGE_REPORT_H
#define DAMAGE_REPORT_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* s_damage_object_result in damage.cpp collects the results of damage to one object.
   The unit uses these flags to choose its reaction before the host sends the report.
   damage_build_object_report translates selected results into the report flags below. */
enum
{
	_damage_result_body_depleted_bit = 0,
	k_damage_result_body_depleted = 1 << _damage_result_body_depleted_bit,
	k_damage_result_hard_reaction = 2,
	_damage_result_delete_object_bit = 2,
	k_damage_result_delete_object = 1 << _damage_result_delete_object_bit,
	_damage_result_shield_depleted_bit = 3,
	k_damage_result_shield_depleted = 1 << _damage_result_shield_depleted_bit,
	k_damage_result_nonhostile = 0x10,
	k_damage_result_campaign_enemy = 0x20,
	k_damage_result_killed_outright = 0x40,
	k_damage_result_lethal_region = 0x80,
	k_damage_result_force_reaction = 0x100,
	k_damage_result_direct_target = 0x200,
	_damage_result_stage_selected_bit = 10,
	k_damage_result_stage_selected = 1 << _damage_result_stage_selected_bit
};

/* Flags of s_damage_report. damage_build_object_report sets them from the event and the results above.
   The aftermath event is the network message that shows the hit on other machines. It sends bits 1
   through 7 and bit 9 of the local report. */
enum
{
	k_damage_report_body_depleted = 0x1,
	k_damage_report_shield_depleted = 0x2,
	k_damage_report_blast = 0x4,
	_damage_report_positive_base_damage_bit = 3,
	k_damage_report_positive_base_damage = 1 << _damage_report_positive_base_damage_bit,
	_damage_report_nonhostile_bit = 4,
	k_damage_report_nonhostile = 1 << _damage_report_nonhostile_bit,
	k_damage_report_no_reaction = 0x20,
	_damage_report_killed_outright_bit = 6,
	k_damage_report_killed_outright = 1 << _damage_report_killed_outright_bit,
	k_damage_report_lethal_region = 0x80,
	k_damage_report_direct_target = 0x100,
	k_damage_report_outside_blast = 0x200,
	_damage_report_delete_object_bit = 10,
	k_damage_report_delete_object = 1 << _damage_report_delete_object_bit,
	k_damage_report_unscored = 0x800
};

/* How a unit reacts to a hit (s_damage_report::reaction_type). unit_choose_damage_reaction makes the choice
   and never returns 4. _unit_death_over_threshold is a death in which the fatal hit plus twice the recent
   body damage before it exceeds a positive hard_death_threshold. The same indices select the hit
   animations in unit_animation_control.cpp. */
enum
{
	_unit_reaction_none = 0,
	_unit_reaction_soft = 1,
	_unit_reaction_hard = 2,
	_unit_death_grounded = 3,
	_unit_death_airborne = 5,
	_unit_death_strong = 6,
	_unit_death_over_threshold = 7
};

/* The player, object and team that get credit for the damage.
   The first three fields match s_effect_owner. Damage reports also read the low player slot
   separately and name the final two bytes. */
struct s_damage_owner
{
	union
	{
		long player_index; /* NONE without a player. The network sends only the slot. */
		short player_index_low;
	};
	long object_index; /* NONE without a responsible object */
	short team; /* NONE if unassigned */
	short padding;
};
CHECK_SIZE(s_damage_owner, 0xc);
CHECK_OFFSET(s_damage_owner, player_index, 0);
CHECK_OFFSET(s_damage_owner, player_index_low, 0);
CHECK_OFFSET(s_damage_owner, object_index, 4);
CHECK_OFFSET(s_damage_owner, team, 8);

/* One report per target. The damage code fills it and the unit chooses its reaction.
   damage_apply_aftermath applies the report. For remote playback, the other machine rebuilds
   the report from the aftermath event and calls the same function. */
struct s_damage_report
{
	/* The low six bits select the attack (e_damage_reporting_kind in damage.h). The top two encode one modifier:
	   0 for none, 1 for a lethal region, 2 for a hit from behind or an attached projectile, 3 for a collision. */
	byte damage_kind;
	byte unknown01[3];
	union
	{
		dword flags; /* k_damage_report_* */
		byte flags_low;
	};
	long definition_index;
	s_damage_owner owner;
	vector3f direction; /* The event's node_direction with the blast flag. Otherwise the event's direction.
	                       Remote playback uses the transmitted unit vector or zero. */
	point3f origin; /* remote playback uses the target position */
	real unused_real; /* Remote playback writes zero here. Nothing reads it. */
	real scale; /* event scale times damage multiplier, also used for the screen flash and player stun */
	real feedback_scale; /* scales controller rumble, camera kick and shake */
	union
	{
		long reaction_animation_index; /* hit animation variant from the hit node. In a normal hit,
		                                  NONE tells the animation lookup to start with variant 0. */
		short reaction_animation_index_low;
	};
	short hit_node_index; /* NONE for an unspecified node when the hit has a model and damage info.
	                         Without either, the field stays zero. Forced deaths and variant child reports also leave it zero. */
	byte unknown42[2];
	real body_damage;   /* fraction of body capacity, clamped to 0 through 9 for transmission */
	real shield_damage; /* fraction of shield capacity, clamped to 0 through 3 for transmission */
	real distance; /* world units, zero on remote playback */
	union
	{
		long reaction_type; /* _unit_reaction_none until a flinch or death is selected */
		dword reaction_type_bits;
	};
};
CHECK_OFFSET(s_damage_report, damage_kind, 0x0);
CHECK_OFFSET(s_damage_report, flags, 0x4);
CHECK_OFFSET(s_damage_report, flags_low, 4);
CHECK_OFFSET(s_damage_report, definition_index, 0x8);
CHECK_OFFSET(s_damage_report, owner, 0xc);
CHECK_OFFSET(s_damage_report, direction, 0x18);
CHECK_OFFSET(s_damage_report, origin, 0x24);
CHECK_OFFSET(s_damage_report, unused_real, 0x30);
CHECK_OFFSET(s_damage_report, scale, 0x34);
CHECK_OFFSET(s_damage_report, feedback_scale, 0x38);
CHECK_OFFSET(s_damage_report, reaction_animation_index, 0x3c);
CHECK_OFFSET(s_damage_report, reaction_animation_index_low, 0x3c);
CHECK_OFFSET(s_damage_report, hit_node_index, 0x40);
CHECK_OFFSET(s_damage_report, body_damage, 0x44);
CHECK_OFFSET(s_damage_report, shield_damage, 0x48);
CHECK_OFFSET(s_damage_report, distance, 0x4c);
CHECK_OFFSET(s_damage_report, reaction_type, 0x50);
CHECK_SIZE(s_damage_report, 0x54);

#endif
