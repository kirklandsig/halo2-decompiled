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

/* What an object is told about the damage it took; the clients of a network game get it too.
   flags: 0x1 the body is depleted, 0x2 the shield is depleted, 0x4 a blast, 0x8 positive base damage,
   0x10 the owner is no enemy, 0x20 no reaction, 0x40 killed outright, 0x80 a hit on a lethal region, 0x100
   the object was hit itself, 0x200 outside the radius or the cone of the blast, 0x400 the object is to be
   deleted, 0x800 the death is not scored. */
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
