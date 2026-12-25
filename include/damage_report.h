#ifndef DAMAGE_REPORT_H
#define DAMAGE_REPORT_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* Damage credit follows the responsible player, object and team. */
struct s_damage_owner
{
	union { long player_index; short player_index_low; };
	long object_index;
	short team;
	short unknown0a;
};
CHECK_SIZE(s_damage_owner, 0xc);
CHECK_OFFSET(s_damage_owner, player_index, 0);
CHECK_OFFSET(s_damage_owner, player_index_low, 0);
CHECK_OFFSET(s_damage_owner, object_index, 4);
CHECK_OFFSET(s_damage_owner, team, 8);

// The host sends these flags with the report to clients.
enum
{
	k_damage_report_body_depleted = 0x1,
	k_damage_report_shield_depleted = 0x2,
	k_damage_report_blast = 0x4,
	k_damage_report_positive_base_damage = 0x8,
	k_damage_report_nonhostile = 0x10,
	k_damage_report_no_reaction = 0x20,
	k_damage_report_killed_outright = 0x40,
	k_damage_report_lethal_region = 0x80,
	k_damage_report_direct_target = 0x100,
	k_damage_report_outside_blast = 0x200,
	k_damage_report_delete_object = 0x400,
	k_damage_report_unscored = 0x800
};

struct s_damage_report
{
	byte damage_kind;
	byte unknown01[3];
	union { dword flags; byte flags_low; };
	long definition_index;
	s_damage_owner owner;
	vector3f direction;
	point3f origin;
	byte unknown30[4];
	real scale;
	real feedback_scale;
	union { long reaction_animation_index; short reaction_animation_index_low; };
	short hit_node_index;
	byte unknown42[2];
	real body_damage;
	real shield_damage;
	real distance;
	long reaction_type;
};
CHECK_OFFSET(s_damage_report, damage_kind, 0x0);
CHECK_OFFSET(s_damage_report, flags, 0x4);
CHECK_OFFSET(s_damage_report, flags_low, 4);
CHECK_OFFSET(s_damage_report, definition_index, 0x8);
CHECK_OFFSET(s_damage_report, owner, 0xc);
CHECK_OFFSET(s_damage_report, direction, 0x18);
CHECK_OFFSET(s_damage_report, origin, 0x24);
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
