/* Equipment pickups, the powers or grenades they give a player and the sounds they play. */

#ifndef EQUIPMENT_H
#define EQUIPMENT_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "tag_links.h"

/* What a piece of equipment gives the player who touches it.
   Touching _equipment_none does nothing. A player can consume _equipment_no_effect and get the
   pickup message and sound without gaining a power.
   _equipment_camouflage adds time to the player's first powerup timer unless the unit already has active
   camouflage. _equipment_second_timed_effect adds time to the second. Both timers count down, but only
   camouflage changes the unit when it starts, extends or expires. */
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

/* The equipment tag, through its pickup sound. It starts with s_item_definition (object_tag_definitions.h),
   and its own fields begin at kind. Of the item's fields this view names the detonation settings,
   which grenades use. The game draws a delay in seconds between delay_lower and delay_upper and rounds
   it to ticks. Zero ticks starts no countdown. The timer advances only while the item is in the level's
   clusters. */
struct s_pickup_equipment_tag
{
	byte unknown00[0x110];
	long detonation_damage_index;
	real delay_lower;
	real delay_upper;
	s_tag_reference countdown_effect;
	byte unknown124[4];
	long detonation_effect_index;
	short kind;  /* e_equipment_kind */
	short grenade_type;  /* Index into the grenade definitions and the unit's grenade counts. */
	real duration_seconds;  /* Powerup activation requires a positive tick count after rounding and casting to short. */
	byte unknown134[4];
	long pickup_sound_index;
};
CHECK_SIZE(s_pickup_equipment_tag, 0x13c);
CHECK_OFFSET(s_pickup_equipment_tag, pickup_sound_index, 0x138);
CHECK_OFFSET(s_pickup_equipment_tag, delay_lower, 0x114);
CHECK_OFFSET(s_pickup_equipment_tag, delay_upper, 0x118);
CHECK_OFFSET(s_pickup_equipment_tag, countdown_effect.tag_index, 0x120);
CHECK_OFFSET(s_pickup_equipment_tag, detonation_damage_index, 0x110);
CHECK_OFFSET(s_pickup_equipment_tag, detonation_effect_index, 0x128);
CHECK_OFFSET(s_pickup_equipment_tag, kind, 0x12c);
CHECK_OFFSET(s_pickup_equipment_tag, grenade_type, 0x12e);
CHECK_OFFSET(s_pickup_equipment_tag, duration_seconds, 0x130);

struct s_equipment_type_definition_view;

extern s_equipment_type_definition_view g_object_type_equipment;

/* Play the equipment's pickup sound at full volume without a world position, unless the pickup sound
   is NONE. The first looks up the tag from an equipment object index; the second takes the equipment
   tag index directly. */
void __fastcall equipment_play_object_pickup_sound(long equipment_index);
void __fastcall equipment_play_tag_pickup_sound(long equipment_definition_index);

#endif
