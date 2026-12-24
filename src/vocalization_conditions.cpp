#include "base_definitions.h"
#include "simulation_objects.h"
#include "globals.h"

// @flags /O2 /arch:SSE /Gr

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

// Maps a fallback index to a dialogue entry in the game globals, or returns -1 if unavailable.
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

// Checks whether the vehicle belongs to the class excluded from normal driving roles.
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
long ai_resolve_vehicle_parent(long object_index);
long clump_classify_side_losses(long clump_index);
bool actor_has_high_base_strength(long actor_index);
long vehicle_get_outermost(long object_index);
short __stdcall unit_get_seat_list(long object_index, s_object_seat *seats, short maximum_count);
long unit_dialogue_get_definition(long unit_index);

PRIVATE inline byte *audio_condition_object(long index)
{
    return (byte *)((s_audio_object_header *)g_object_headers->data)[index & 0xffff].object;
}

PRIVATE __forceinline bool audio_condition_parent(byte *unit)
{
    return *(short *)(unit + 0x1fc) != NONE &&
        (g_object_headers->data + (*(long *)(unit + 0x14) & 0xffff) * 12)[3] == 1;
}

// Tests an object against a vocalization condition and reduces the weight for a wildcard.
// @retail 0x20bbb0
bool __stdcall vocalization_is_object_match(short condition, long object_index, real *weight)
{
    bool result = true;
    if (object_index != NONE)
    {
        byte *object = audio_condition_object(object_index);
        byte *unit = NULL;
        byte *actor = NULL;
        if ((1 << object[0xaa]) & 3)
        {
            unit = object;
            long actor_index = *(long *)(unit + 0x12c);
            if (actor_index != NONE)
                actor = g_actors->data + (actor_index & 0xffff) * 0x888;
        }
        result = false;
        switch (condition)
        {
        case 0:
            if (weight)
                *weight *= 0.8f;
            result = true;
            break;
        case 1:
            if (unit)
                result = *(long *)(unit + 0x13c) != NONE;
            break;
        case 2:
            result = actor != NULL;
            break;
        case 3:
            result = object[0xaa] == 0 && !TEST_FIELD_BIT(((s_object_view *)object)->is_body_depleted);
            break;
        case 4:
            result = object[0xaa] == 0 && TEST_FIELD_BIT(((s_object_view *)object)->is_body_depleted);
            break;
        case 5:
            result = object[0xaa] == 1 && !vocalization_is_turret(object_index);
            break;
        case 6:
            result = object[0xaa] == 5;
            break;
        case 7:
            if (unit)
                result = *(long *)(unit + 0x13c) != NONE || *(long *)(unit + 0x12c) != NONE;
            break;
        case 8:
            if (unit && unit[0xaa] == 1)
                result = vocalization_is_turret(ai_resolve_vehicle_parent(object_index));
            break;
        case 9:
            if (unit)
                result = *(short *)(unit + 0x1fc) != NONE;
            break;
        case 10:
            if (unit && audio_condition_parent(unit))
                result = vocalization_is_turret(ai_resolve_vehicle_parent(*(long *)(unit + 0x14)));
            break;
        case 11:
            if (unit)
            {
                if (audio_condition_parent(unit))
                {
                    byte *parent = audio_condition_object(*(long *)(unit + 0x14));
                    result = *(long *)(parent + 0x248) == object_index;
                }
            }
            break;
        case 12:
            if (unit)
            {
                if (audio_condition_parent(unit))
                {
                    byte *parent = audio_condition_object(*(long *)(unit + 0x14));
                    result = *(long *)(parent + 0x24c) == object_index;
                }
            }
            break;
        case 13:
            if (unit)
            {
                if (audio_condition_parent(unit))
                {
                    byte *parent = audio_condition_object(*(long *)(unit + 0x14));
                    result = *(long *)(parent + 0x248) != object_index && *(long *)(parent + 0x24c) != object_index;
                }
            }
            break;
        case 14:
            if (actor)
            {
                long clump = *(long *)(actor + 0x7c);
                if (clump != NONE)
                    result = *(short *)(g_clumps->data + (clump & 0xffff) * 0x50 + 0x26) == 1;
            }
            break;
        case 15:
            if (actor)
            {
                long clump = *(long *)(actor + 0x7c);
                if (clump != NONE)
                    result = *(short *)(g_clumps->data + (clump & 0xffff) * 0x50 + 0x26) == 1 && (short)clump_classify_side_losses(clump) == 1;
            }
            break;
        case 16:
            if (actor)
            {
                long clump = *(long *)(actor + 0x7c);
                if (clump != NONE)
                    result = *(short *)(g_clumps->data + (clump & 0xffff) * 0x50 + 0x26) == 1 && (short)clump_classify_side_losses(clump) == 2;
            }
            break;
        case 17:
            if (unit)
            {
                long player = *(long *)(unit + 0x13c);
                if (player != NONE)
                    result = g_player_records->data[(player & 0xffff) * 0x21c + 0x88] == 0;
            }
            break;
        case 18:
            if (unit)
            {
                long player = *(long *)(unit + 0x13c);
                if (player != NONE)
                    result = g_player_records->data[(player & 0xffff) * 0x21c + 0x88] == 1;
            }
            break;
        case 19:
            if (actor)
                result = *(short *)(actor + 0x24) == 6;
            break;
        case 20:
            if (actor)
                result = actor_has_high_base_strength(*(long *)(unit + 0x12c));
            break;
        case 21:
            if (unit)
            {
                byte *parent;
                if (audio_condition_parent(unit) &&
                    (parent = audio_condition_object(*(long *)(unit + 0x14)),
                    *(long *)(parent + 0x24c) == object_index || *(long *)(parent + 0x248) == object_index))
                {
                    s_object_seat seats[64];
                    result = true;
                    short count = unit_get_seat_list(vehicle_get_outermost(*(long *)(unit + 0x14)), seats, 64);
                    for (short i = 0; i < count; i++)
                    {
                        long occupant = unit_seat_find_seated_child(seats[i].object_index, seats[i].seat_index);
                        if (occupant != NONE && occupant != object_index)
                        {
                            byte *vehicle = audio_condition_object(seats[i].object_index);
                            if (*(long *)(vehicle + 0x24c) == occupant || *(long *)(vehicle + 0x248) == occupant)
                            {
                                result = false;
                                break;
                            }
                        }
                    }
                }
            }
            break;
        case 22:
            if (unit)
            {
                long definition_index = unit_dialogue_get_definition(object_index);
                if (definition_index != NONE)
                    result = !(g_tag_instances[definition_index & 0xffff].bytes[8] & 1);
            }
            break;
        case 23:
            if (unit)
            {
                long definition_index = unit_dialogue_get_definition(object_index);
                if (definition_index != NONE)
                    result = (g_tag_instances[definition_index & 0xffff].bytes[8] & 1) != 0;
            }
            break;
        case 24:
            if (object[0xaa] == 5)
            {
                byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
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
