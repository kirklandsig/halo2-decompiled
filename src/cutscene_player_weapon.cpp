// @flags /O2 /arch:SSE /Gr
/* Puts a weapon like the player's own on an object, so that an object in a cutscene can carry the weapon that
   the player had. A script command calls it (hs_object_attach_player_weapon). */

#include "base_definitions.h"
#include "globals.h"
#include "unit_weapon_views.h"

struct s_effect_owner;
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *creation);
void __stdcall object_attach_by_markers(long parent_index, long parent_marker_name, long object_index, long child_marker_name);
void object_change_scale(long object_index, real scale, real seconds);
long unit_find_unused_weapon(long unit_index);
long players_first_active_local_player(void);
bool local_player_is_active(long local_player_index);
long player_get_index(long local_player_index);

struct s_object_pool_entry_view
{
    byte field_0[3];
    byte object_type;
    byte field_4[4];
    byte *instance;
};

struct s_object_flag_bits_view
{
    byte field_0[0x10a];
    word field_10a0 : 1;
    word field_10a1 : 1;
    word body_depleted : 1;
    word field_10a3 : 13;
};

__forceinline byte *object_pool_get_object(s_record_pool *objects, long object_index)
{
    return ((s_object_pool_entry_view *)objects->data)[object_index & 0xffff].instance;
}

struct s_player_controlled_unit
{
    byte unknown000[0x2c];
    long unit_index;
    byte unknown030[0x21c - 0x30];
};

__forceinline bool object_flag_bits_is_dead(s_object_flag_bits_view const *object)
{
    return TEST_FIELD_BIT(object->body_depleted);
}

/* The weapon tags to choose from. There is room for four, and nothing checks that limit. */
struct s_tag_candidates
{
    long count;
    long tags[4];
};

/* Creates a new weapon and attaches it to an object, marker to marker. The kind of weapon is chosen from
   those of the first local player with a living unit. If there are none, it comes from the two weapons of
   the scenario's first starting profile, and if those are missing too, from the weapons in the object's own
   definition, but only if the object is a biped. */
// @retail 0x13c250
void __stdcall object_attach_player_weapon(long object_index, long object_marker_name, long weapon_marker_name)
{
    s_tag_candidates candidates;
    byte placement[0xc4];
    if (object_index != NONE)
    {
        candidates.count = 0;
        long local_player_index = players_first_active_local_player();
        for (; local_player_index != NONE; local_player_index = local_player_next_inline(local_player_index))
        {
            if (local_player_is_active(local_player_index))
            {
                long player_unit = ((s_player_controlled_unit *)g_player_records->data)[player_get_index(local_player_index) & 0xffff].unit_index;
                if (player_unit != NONE && !object_flag_bits_is_dead((s_object_flag_bits_view *)object_pool_get_object(g_object_headers, player_unit)))
                {
                    long current_weapon = unit_get_current_weapon(player_unit);
                    /* The unit is looked up twice here to match the original's code. */
                    long next_weapon = unit_weapon_in_slot(unit_weapon_view_get(player_unit), unit_weapon_view_get(player_unit)->next_weapon_index);
                    long unused_weapon = unit_find_unused_weapon(player_unit);
                    if (current_weapon != NONE)
                    {
                        long position = candidates.count++;
                        candidates.tags[position] = *(long *)object_pool_get_object(g_object_headers, current_weapon);
                    }
                    if (next_weapon != NONE)
                    {
                        long position = candidates.count++;
                        candidates.tags[position] = *(long *)object_pool_get_object(g_object_headers, next_weapon);
                    }
                    if (unused_weapon != NONE)
                    {
                        long position = candidates.count++;
                        candidates.tags[position] = *(long *)object_pool_get_object(g_object_headers, unused_weapon);
                    }
                    break;
                }
            }
        }
        if (candidates.count == 0)
        {
            byte *scenario = (byte *)g_scenario;
            if (*(long *)(scenario + 0xf8) > 0)
            {
                byte *starting_profile = *(byte **)(scenario + 0xfc);
                long profile_weapon_tag = *(long *)(starting_profile + 0x2c);
                if (profile_weapon_tag != NONE)
                {
                    long position = candidates.count++;
                    candidates.tags[position] = profile_weapon_tag;
                }
                profile_weapon_tag = *(long *)(starting_profile + 0x38);
                if (profile_weapon_tag != NONE)
                {
                    long position = candidates.count++;
                    candidates.tags[position] = profile_weapon_tag;
                }
            }
            if (candidates.count == 0)
            {
                s_object_pool_entry_view *header = &((s_object_pool_entry_view *)g_object_headers->data)[object_index & 0xffff];
                if (header->object_type == 0)
                {
                    byte *definition = (byte *)g_tag_instances[*(long *)header->instance & 0xffff].bytes;
                    long weapon_count = *(long *)(definition + 0x1c0);
                    for (long entry_index = 0; entry_index < weapon_count; entry_index++)
                    {
                        long definition_weapon_tag = *(long *)(*(byte **)(definition + 0x1c4) + entry_index * 8 + 4);
                        if (definition_weapon_tag != NONE)
                        {
                            long position = candidates.count++;
                            candidates.tags[position] = definition_weapon_tag;
                        }
                    }
                }
            }
        }
        /* The choice goes by the state name in the weapon's tag (+0x288), a string handle that also selects
           the unit's animations. 0x5000720 is taken at once; otherwise the lowest rank wins, and among equal
           ranks the first. */
        long chosen_tag = NONE;
        long best = NONE;
        long best_rank = 0x7fffffff;
        for (long index = 0; index < candidates.count; index++)
        {
            long candidate_tag = candidates.tags[index];
            long rank;
            switch (*(long *)((byte *)g_tag_instances[candidate_tag & 0xffff].bytes + 0x288))
            {
            case 0x500000a:
            case 0x5000722:
                rank = 2;
                break;
            case 0x6000721:
                rank = 1;
                break;
            case 0x700071e:
            case 0x700071f:
                rank = 3;
                break;
            case 0x5000720:
                chosen_tag = candidate_tag;
                goto choice_made;
            default:
                rank = 4;
                break;
            }
            if (best == NONE || rank < best_rank)
            {
                best_rank = rank;
                best = candidate_tag;
            }
        }
choice_made:
        if (chosen_tag == NONE)
            chosen_tag = best;
        if (chosen_tag != NONE)
        {
            object_placement_set_defaults(placement, chosen_tag, object_index, 0);
            long weapon_index = object_new_from_placement(placement);
            if (weapon_index != NONE)
            {
                object_attach_by_markers(object_index, object_marker_name, weapon_index, weapon_marker_name);
                object_change_scale(weapon_index, 1.0f, 0.0f);
            }
        }
    }
}
