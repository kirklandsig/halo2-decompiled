// @flags /O2 /arch:SSE /Gr
// Tests the source and target of a dialogue event before the rules choose a speaker and a subject.
// Start at vocalization_is_object_match, whose cases follow e_vocalization_object_condition below.
// The file also looks up fallback lines, which the code requests by a fixed number without an event or its rules,
// such as a unit's cries of pain.

#include "object_kinds.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "damage.h"
#include "globals.h"
#include "vocalization_conditions.h"
#include "vocalization_records.h"
#include "ai.h"
#include "ai_clumps.h"
#include "actor_threat_assessment.h"
#include "actor_behavior_vehicle_enter.h"
#include "unit_object_type.h"
#include "unit_spoken_lines.h"
#include "ai_globals_definition.h"
#include "ai_team_sides.h"
#include "object_datum.h"
#include "player_datum.h"
#include "projectile_datum.h"
#include "vehicle_tag_definition.h"
#include "units.h"

// What a dialogue rule can ask of the source or the target of an event.
// A unit can be a character or a vehicle. An actor supplies a unit's AI.
enum e_vocalization_object_condition
{
	_dialogue_any_object = 0,
	_dialogue_player_unit = 1,
	_dialogue_actor_unit = 2,
	_dialogue_living_biped = 3,
	_dialogue_dead_biped = 4,
	_dialogue_vehicle_except_turret = 5,
	_dialogue_projectile = 6,
	_dialogue_player_or_actor = 7,
	_dialogue_turret_vehicle = 8,
	_dialogue_seated_unit = 9,
	_dialogue_turret_occupant = 10,
	_dialogue_driver = 11,
	_dialogue_gunner = 12,
	_dialogue_passenger = 13,
	_dialogue_postcombat = 14,
	_dialogue_postcombat_light_losses = 15,
	_dialogue_postcombat_heavy_losses = 16,
	// The next two ask which of the two campaign characters the player who controls the unit appears as.
	_dialogue_player_is_first_character = 17,  // player model k_first_player_representation
	_dialogue_player_is_second_character = 18,  // player model k_second_player_representation
	_dialogue_heretic_actor = 19,
	_dialogue_high_base_strength = 20,
	_dialogue_only_driver_or_gunner = 21,
	// The last bit asked for is k_dialogue_voice_flag of the unit's voice. The code does not show what it means.
	_dialogue_voice_bit_clear = 22,
	_dialogue_voice_bit_set = 23,
	_dialogue_projectile_reports_grenade_damage = 24
};

enum
{
	k_dialogue_voice_flag = 1  // in s_dialogue_voice::flags, of unknown meaning
};

#define k_unspecified_object_weight 0.8f

// The start of the unit's own dialogue tag, the voice it speaks with. s_dialogue_definition_sounds in
// unit_dialogue_state.h describes the rest of that tag.
struct s_dialogue_voice
{
	byte unknown00[8];
	byte flags;
};
CHECK_OFFSET(s_dialogue_voice, flags, 8);
CHECK_OFFSET(s_clump, state, 0x26);
CHECK_OFFSET(s_player_datum, settings.representation_index, 0x88);

// Returns the line type of a fallback request such as a cry of pain, or NONE if the dialogue table lacks it.
// The index is the fixed number of the request, such as a _cry_ name in unit_animation_control.cpp.
// @retail 0x20ba00
short unit_dialogue_get_fallback_entry(short fallback_index)
{
	short result = NONE;
	s_tag_header_globals *globals = g_globals_tag;
	if (globals && globals->ai_globals_count > 0)
	{
		long definition_index = globals->ai_globals->dialogue_tag_index;
		if (definition_index != NONE)
		{
			s_vocalization_table *table = (s_vocalization_table *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
			if (table && fallback_index >= 0 && fallback_index < table->fallback_count)
				result = table->fallback_entries[fallback_index].line_type;
		}
	}
	return result;
}

// Returns whether a vehicle is a turret, which is a vehicle of the no-drive type.
// @retail 0x20bb70
bool vocalization_is_turret(long object_index)
{
	bool result = false;
	long definition_index = OBJECT_DATUM_AT(object_index)->definition_index;
	s_vehicle_tag_definition *definition = (s_vehicle_tag_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
	if (definition->type == _vehicle_no_drive)
		result = true;
	return result;
}

// Returns a unit's record. The index is passed by value, so that the seat is read before the object pool.
PRIVATE inline s_unit_record *dialogue_unit_get(long unit_index)
{
	return (s_unit_record *)OBJECT_DATUM_AT(unit_index);
}

// Returns whether a unit sits in a seat of a vehicle.
PRIVATE __forceinline bool dialogue_unit_in_vehicle(s_unit_record *unit)
{
	return unit->parent_seat_index != NONE &&
		((s_object_header_datum *)g_object_headers->data)[unit->parent_index & k_object_pool_index_mask].type == _object_kind_vehicle;
}

// Returns which character a player appears as. Dialogue compares it as an unsigned byte.
PRIVATE __forceinline byte dialogue_player_representation(long player_index)
{
	return ((s_player_datum *)g_player_records->data)[player_index & k_record_pool_index_mask].settings.representation_byte;
}

// Returns whether an object meets a vocalization rule's condition. The any-object condition reduces the weight for
// each supplied object it matches. For a missing object it is the only condition that passes, and leaves the weight
// unchanged.
// @retail 0x20bbb0
bool __stdcall vocalization_is_object_match(short condition, long object_index, real *weight)
{
	bool result = true;
	if (object_index != NONE)
	{
		// Only a unit can supply player or actor information.
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		s_unit_record *unit = NULL;
		s_actor_view *actor = NULL;
		if ((1 << object->object_type) & k_object_unit_mask)
		{
			unit = (s_unit_record *)object;
			long actor_index = unit->actor_index;
			if (actor_index != NONE)
				actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
		}

		// Check who controls the object and what kind of object it is.
		result = false;
		switch (condition)
		{
		case _dialogue_any_object:
			if (weight)
				*weight *= k_unspecified_object_weight;
			result = true;
			break;
		case _dialogue_player_unit:
			if (unit)
				result = unit->controlling_player != NONE;
			break;
		case _dialogue_actor_unit:
			result = actor != NULL;
			break;
		case _dialogue_living_biped:
			result = object->object_type == _object_kind_biped && !TEST_FIELD_BIT(object->body_depleted);
			break;
		case _dialogue_dead_biped:
			result = object->object_type == _object_kind_biped && TEST_FIELD_BIT(object->body_depleted);
			break;
		case _dialogue_vehicle_except_turret:
			result = object->object_type == _object_kind_vehicle && !vocalization_is_turret(object_index);
			break;
		case _dialogue_projectile:
			result = object->object_type == _object_kind_projectile;
			break;
		case _dialogue_player_or_actor:
			if (unit)
				result = unit->controlling_player != NONE || unit->actor_index != NONE;
			break;

		// Resolve attached vehicles before testing for a turret.
		case _dialogue_turret_vehicle:
			if (unit && unit->object_type == _object_kind_vehicle)
				result = vocalization_is_turret(ai_resolve_vehicle_parent(object_index));
			break;
		case _dialogue_seated_unit:
			if (unit)
				result = unit->parent_seat_index != NONE;
			break;
		case _dialogue_turret_occupant:
			if (unit && dialogue_unit_in_vehicle(unit))
				result = vocalization_is_turret(ai_resolve_vehicle_parent(unit->parent_index));
			break;
		case _dialogue_driver:
			if (unit)
			{
				if (dialogue_unit_in_vehicle(unit))
				{
					s_unit_record *parent = dialogue_unit_get(unit->parent_index);
					result = parent->driver_index == object_index;
				}
			}
			break;
		case _dialogue_gunner:
			if (unit)
			{
				if (dialogue_unit_in_vehicle(unit))
				{
					s_unit_record *parent = dialogue_unit_get(unit->parent_index);
					result = parent->gunner_index == object_index;
				}
			}
			break;
		case _dialogue_passenger:
			if (unit)
			{
				if (dialogue_unit_in_vehicle(unit))
				{
					s_unit_record *parent = dialogue_unit_get(unit->parent_index);
					result = parent->driver_index != object_index && parent->gunner_index != object_index;
				}
			}
			break;

		// A clump groups nearby actors on one team. Losses include all clumps on the actor's side.
		// Casualties below 20 percent of current membership count as light, at least 80 percent
		// as heavy. The general postcombat rule accepts any loss rate.
		case _dialogue_postcombat:
			if (actor)
			{
				long clump_index = actor->clump_index;
				if (clump_index != NONE)
					result = ((s_clump *)g_clumps->data)[clump_index & k_record_pool_index_mask].state == _clump_postcombat;
			}
			break;
		case _dialogue_postcombat_light_losses:
			if (actor)
			{
				long clump_index = actor->clump_index;
				if (clump_index != NONE)
					result = ((s_clump *)g_clumps->data)[clump_index & k_record_pool_index_mask].state == _clump_postcombat &&
						(short)clump_classify_side_losses(clump_index) == _clump_light_losses;
			}
			break;
		case _dialogue_postcombat_heavy_losses:
			if (actor)
			{
				long clump_index = actor->clump_index;
				if (clump_index != NONE)
					result = ((s_clump *)g_clumps->data)[clump_index & k_record_pool_index_mask].state == _clump_postcombat &&
						(short)clump_classify_side_losses(clump_index) == _clump_heavy_losses;
			}
			break;

		// Some lines depend on player appearance, team or character strength.
		// The two player tests know only the campaign's player models 0 and 1. Models 0 and 2 use the standard
		// HUD and models 1 and 3 use the alternate HUD (first_person_users.h). The multiplayer models 2 and 3
		// fail both tests.
		case _dialogue_player_is_first_character:
			if (unit)
			{
				long player_index = unit->controlling_player;
				if (player_index != NONE)
					result = dialogue_player_representation(player_index) == k_first_player_representation;
			}
			break;
		case _dialogue_player_is_second_character:
			if (unit)
			{
				long player_index = unit->controlling_player;
				if (player_index != NONE)
					result = dialogue_player_representation(player_index) == k_second_player_representation;
			}
			break;
		case _dialogue_heretic_actor:
			if (actor)
				result = actor->team == k_ai_heretic_team;
			break;
		case _dialogue_high_base_strength:
			if (actor)
				result = actor_has_high_base_strength(unit->actor_index);
			break;

		// No other driver or gunner may occupy the first 64 seats listed for the joined vehicles.
		case _dialogue_only_driver_or_gunner:
			if (unit)
			{
				s_unit_record *parent;
				if (dialogue_unit_in_vehicle(unit) &&
					(parent = dialogue_unit_get(unit->parent_index),
					parent->gunner_index == object_index || parent->driver_index == object_index))
				{
					s_object_seat seats[k_dialogue_seat_limit];
					result = true;
					short seat_count = unit_get_seat_list(vehicle_get_outermost(unit->parent_index),
						seats, k_dialogue_seat_limit);
					for (short i = 0; i < seat_count; i++)
					{
						long occupant_index = unit_seat_find_seated_child(seats[i].object_index, seats[i].seat_index);
						if (occupant_index != NONE && occupant_index != object_index)
						{
							s_unit_record *vehicle = dialogue_unit_get(seats[i].object_index);
							if (vehicle->gunner_index == occupant_index || vehicle->driver_index == occupant_index)
							{
								result = false;
								break;
							}
						}
					}
				}
			}
			break;

		// The voice tests require a dialogue tag even when the flag must be clear.
		case _dialogue_voice_bit_clear:
			if (unit)
			{
				long definition_index = unit_dialogue_get_definition(object_index);
				if (definition_index != NONE)
					result = !(((s_dialogue_voice *)g_tag_instances[definition_index & k_tag_index_mask].bytes)->flags &
						k_dialogue_voice_flag);
			}
			break;
		case _dialogue_voice_bit_set:
			if (unit)
			{
				long definition_index = unit_dialogue_get_definition(object_index);
				if (definition_index != NONE)
					result = (((s_dialogue_voice *)g_tag_instances[definition_index & k_tag_index_mask].bytes)->flags &
						k_dialogue_voice_flag) != 0;
			}
			break;

		// The dialogue test compares the entire reporting byte for both grenade kinds.
		// Projectile damage uses only its low six bits for the attack category.
		case _dialogue_projectile_reports_grenade_damage:
			if (object->object_type == _object_kind_projectile)
			{
				s_projectile_definition *definition =
					(s_projectile_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
				if (definition->damage_reporting_type == _damage_nonsticky_grenade ||
					definition->damage_reporting_type == _damage_sticky)
					result = true;
			}
			break;
		}
	}
	else if (condition != _dialogue_any_object)
		result = false;
	return result;
}
