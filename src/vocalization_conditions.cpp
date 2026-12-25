// @flags /O2 /arch:SSE /Gr
/* The conditions that the rules for spoken lines put on the speaker, the target and other objects, and the
   lookup of the lines that units say by themselves. */
#include "object_kinds.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "simulation_objects.h"
#include "globals.h"
#include "vocalization_conditions.h"
#include "ai.h"
#include "ai_clumps.h"
#include "actor_threat_assessment.h"
#include "actor_behavior_vehicle_enter.h"
#include "unit_object_type.h"
#include "unit_spoken_lines.h"

struct s_audio_object_header
{
	byte unknown00[8];
	long *object;
};

struct s_audio_object_definition
{
	byte unknown000[0x1f0];
	short type;
};

struct s_audio_lookup_root
{
	byte unknown00[0xc8];
	long count;
	byte *entries;
};

struct s_audio_lookup_entry
{
	short value;
	short unknown02;
};

struct s_audio_lookup_table
{
	byte unknown00[0x24];
	long count;
	s_audio_lookup_entry *entries;
};

// Returns the line type for one of the lines that units say by themselves, such as cries of pain or death, or
// NONE if there is none. The dialogue tag that the game globals name holds the table.
// @retail 0x20ba00
short unit_dialogue_get_fallback_entry(short index)
{
	short result = NONE;
	s_audio_lookup_root *root = (s_audio_lookup_root *)g_globals_tag;
	if (root && root->count > 0)
	{
		long definition_index = *(long *)(root->entries + 0x64);
		if (definition_index != NONE)
		{
			s_audio_lookup_table *table = (s_audio_lookup_table *)g_tag_instances[definition_index & 0xffff].data;
			if (table && index >= 0 && index < table->count)
				result = table->entries[index].value;
		}
	}
	return result;
}

// Tells whether a vehicle is a turret (vehicle type 6).
// @retail 0x20bb70
bool vocalization_is_turret(long object_index)
{
	bool result = false;
	long definition_index = *((s_audio_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_audio_object_definition *definition = (s_audio_object_definition *)g_tag_instances[definition_index & 0xffff].data;
	if (definition->type == 6)
		result = true;
	return result;
}

#include "units.h"

PRIVATE inline byte *audio_condition_object(long index)
{
    return (byte *)((s_audio_object_header *)g_object_headers->data)[index & 0xffff].object;
}

/* Tells whether a unit sits in a vehicle. */
PRIVATE __forceinline bool audio_condition_parent(s_unit_record *unit)
{
    return unit->parent_seat_index != NONE &&
        (g_object_headers->data + (unit->parent_index & 0xffff) * 12)[3] == 1;
}

// Tests an object against a vocalization rule. Condition 0 accepts any object and multiplies its weight
// by 0.8 to favor more specific rules. With no object only condition 0 passes and the weight stays unchanged.
// @retail 0x20bbb0
bool __stdcall vocalization_is_object_match(short condition, long object_index, real *weight)
{
    bool result = true;
    if (object_index != NONE)
    {
        s_object_common_datum *object = (s_object_common_datum *)audio_condition_object(object_index);
        s_unit_record *unit = NULL;
        s_actor_view *actor = NULL;
        if ((1 << object->object_type) & k_object_unit_mask)
        {
            unit = (s_unit_record *)object;
            long actor_index = unit->actor_index;
            if (actor_index != NONE)
                actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
        }
        result = false;
        switch (condition)
        {
        case 0: // any object
            if (weight)
                *weight *= 0.8f;
            result = true;
            break;
        case 1: // controlled by a player
            if (unit)
                result = unit->controlling_player != NONE;
            break;
        case 2: // has an actor
            result = actor != NULL;
            break;
        case 3: // a living biped
            result = object->object_type == _object_kind_biped && !TEST_FIELD_BIT(((s_object_view *)object)->body_depleted);
            break;
        case 4: // a dead biped
            result = object->object_type == _object_kind_biped && TEST_FIELD_BIT(((s_object_view *)object)->body_depleted);
            break;
        case 5: // a vehicle, but not a turret
            result = object->object_type == _object_kind_vehicle && !vocalization_is_turret(object_index);
            break;
        case 6: // a projectile
            result = object->object_type == _object_kind_projectile;
            break;
        case 7: // controlled by a player or an actor
            if (unit)
                result = unit->controlling_player != NONE || unit->actor_index != NONE;
            break;
        case 8: // The vehicle resolves to a turret after checking its controlling parent.
            if (unit && unit->object_type == _object_kind_vehicle)
                result = vocalization_is_turret(ai_resolve_vehicle_parent(object_index));
            break;
        case 9: // sits in a seat
            if (unit)
                result = unit->parent_seat_index != NONE;
            break;
        case 10: // The seat belongs to a vehicle that resolves to a turret.
            if (unit && audio_condition_parent(unit))
                result = vocalization_is_turret(ai_resolve_vehicle_parent(unit->parent_index));
            break;
        case 11: // the driver of a vehicle
            if (unit)
            {
                if (audio_condition_parent(unit))
                {
                    byte *parent = audio_condition_object(unit->parent_index);
                    result = ((s_unit_record *)parent)->driver_index == object_index;
                }
            }
            break;
        case 12: // the gunner of a vehicle
            if (unit)
            {
                if (audio_condition_parent(unit))
                {
                    byte *parent = audio_condition_object(unit->parent_index);
                    result = ((s_unit_record *)parent)->gunner_index == object_index;
                }
            }
            break;
        case 13: // a passenger who is neither the driver nor the gunner
            if (unit)
            {
                if (audio_condition_parent(unit))
                {
                    byte *parent = audio_condition_object(unit->parent_index);
                    result = ((s_unit_record *)parent)->driver_index != object_index && ((s_unit_record *)parent)->gunner_index != object_index;
                }
            }
            break;
        case 14: // its clump has just been in a fight (state 1)
            if (actor)
            {
                long clump = actor->clump_index;
                if (clump != NONE)
                    result = *(short *)(g_clumps->data + (clump & 0xffff) * 0x50 + 0x26) == 1;
            }
            break;
        case 15: // the same, with few losses on its side
            if (actor)
            {
                long clump = actor->clump_index;
                if (clump != NONE)
                    result = *(short *)(g_clumps->data + (clump & 0xffff) * 0x50 + 0x26) == 1 && (short)clump_classify_side_losses(clump) == 1;
            }
            break;
        case 16: // the same, with heavy losses on its side
            if (actor)
            {
                long clump = actor->clump_index;
                if (clump != NONE)
                    result = *(short *)(g_clumps->data + (clump & 0xffff) * 0x50 + 0x26) == 1 && (short)clump_classify_side_losses(clump) == 2;
            }
            break;
        case 17: // a player whose byte 0x88 is 0
            if (unit)
            {
                long player = unit->controlling_player;
                if (player != NONE)
                    result = g_player_records->data[(player & 0xffff) * 0x21c + 0x88] == 0;
            }
            break;
        case 18: // a player whose byte 0x88 is 1
            if (unit)
            {
                long player = unit->controlling_player;
                if (player != NONE)
                    result = g_player_records->data[(player & 0xffff) * 0x21c + 0x88] == 1;
            }
            break;
        case 19: // an actor of team 6
            if (actor)
                result = actor->team == 6;
            break;
        case 20: // an actor of a strong character
            if (actor)
                result = actor_has_high_base_strength(unit->actor_index);
            break;
        case 21: // the driver or gunner, with nobody else at the wheel or a gun of the joined vehicles
            if (unit)
            {
                byte *parent;
                if (audio_condition_parent(unit) &&
                    (parent = audio_condition_object(unit->parent_index),
                    ((s_unit_record *)parent)->gunner_index == object_index || ((s_unit_record *)parent)->driver_index == object_index))
                {
                    s_object_seat seats[64];
                    result = true;
                    short count = unit_get_seat_list(vehicle_get_outermost(unit->parent_index), seats, 64);
                    for (short i = 0; i < count; i++)
                    {
                        long occupant = unit_seat_find_seated_child(seats[i].object_index, seats[i].seat_index);
                        if (occupant != NONE && occupant != object_index)
                        {
                            s_unit_record *vehicle = (s_unit_record *)audio_condition_object(seats[i].object_index);
                            if (vehicle->gunner_index == occupant || vehicle->driver_index == occupant)
                            {
                                result = false;
                                break;
                            }
                        }
                    }
                }
            }
            break;
        case 22: // its dialogue tag does not have flag 1
            if (unit)
            {
                long definition_index = unit_dialogue_get_definition(object_index);
                if (definition_index != NONE)
                    result = !(g_tag_instances[definition_index & 0xffff].bytes[8] & 1);
            }
            break;
        case 23: // its dialogue tag has flag 1
            if (unit)
            {
                long definition_index = unit_dialogue_get_definition(object_index);
                if (definition_index != NONE)
                    result = (g_tag_instances[definition_index & 0xffff].bytes[8] & 1) != 0;
            }
            break;
        case 24: // a projectile whose attack category byte is exactly 0x15 or 0x16
            if (object->object_type == _object_kind_projectile)
            {
                byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
                if (definition[0x128] == 0x15 || definition[0x128] == 0x16)
                    result = true;
            }
            break;
        }
    }
    else if (condition != 0)
        result = false;
    return result;
}
