/* Equipment, one of the kinds of items: its object type, its placement from the scenario and its pickup
   sounds. */

#ifndef EQUIPMENT_H
#define EQUIPMENT_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_equipment_type_definition_view;

/* Plays the pickup sound of an equipment object, if its tag has one. */
void __fastcall equipment_play_object_pickup_sound(long equipment_index);

/* Plays the pickup sound of an equipment tag, if it has one. */
void __fastcall equipment_play_tag_pickup_sound(long equipment_definition_index);

extern s_equipment_type_definition_view g_object_type_equipment;

enum e_equipment_kind
{
	_equipment_none = 0,
	_equipment_no_effect = 1,
	_equipment_shield_overcharge = 2,
	_equipment_camouflage = 3,
	_equipment_second_timed_effect = 4,
	_equipment_healing = 5,
	_equipment_grenade = 6
};

/* The part of an equipment tag that says what picking it up gives. */
struct s_pickup_equipment_tag
{
	byte unknown00[0x110];
	long detonation_damage_index;
	byte unknown114[0x128 - 0x114];
	long detonation_effect_index;
	short kind;
	short grenade_type;
	real duration_seconds;
};
CHECK_OFFSET(s_pickup_equipment_tag, detonation_damage_index, 0x110);
CHECK_OFFSET(s_pickup_equipment_tag, detonation_effect_index, 0x128);
CHECK_OFFSET(s_pickup_equipment_tag, kind, 0x12c);
CHECK_OFFSET(s_pickup_equipment_tag, grenade_type, 0x12e);
CHECK_OFFSET(s_pickup_equipment_tag, duration_seconds, 0x130);

#endif
