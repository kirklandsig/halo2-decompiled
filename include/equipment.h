/* Equipment pickups, the powers or grenades they give a player and the sounds they play. */

#ifndef EQUIPMENT_H
#define EQUIPMENT_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Touching _equipment_none does nothing. A player can consume _equipment_no_effect and get the
   pickup message and sound without gaining a power. */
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
	short kind;  /* e_equipment_kind */
	short grenade_type;  /* Index into the grenade definitions and the unit's grenade counts. */
	real duration_seconds;  /* Powerup activation requires a positive tick count after rounding and casting to short. */
};
CHECK_OFFSET(s_pickup_equipment_tag, detonation_damage_index, 0x110);
CHECK_OFFSET(s_pickup_equipment_tag, detonation_effect_index, 0x128);
CHECK_OFFSET(s_pickup_equipment_tag, kind, 0x12c);
CHECK_OFFSET(s_pickup_equipment_tag, grenade_type, 0x12e);
CHECK_OFFSET(s_pickup_equipment_tag, duration_seconds, 0x130);

struct s_equipment_type_definition_view;

extern s_equipment_type_definition_view g_object_type_equipment;

/* Both calls play a nonspatial sound at full volume unless the pickup sound is NONE. */
void __fastcall equipment_play_object_pickup_sound(long equipment_index);
void __fastcall equipment_play_tag_pickup_sound(long equipment_definition_index);

#endif
