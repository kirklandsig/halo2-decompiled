// @flags /O2 /arch:SSE /Gr
/* Applies the damage, breakable surface, melee and pickup events that a machine receives in a network game.
   The other functions of these event classes are in simulation_unit_events.cpp. The code that calls them
   ignores their result. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "event_definitions.h"
#include <string.h>

__declspec(noinline) void *cache_tag_get_in_group(long group_tag, long tag_index);
void damage_apply_remote_permutation(long region_index, long object_index, long permutation_index, long mode);
struct s_surface_shatter_event;
void __stdcall breakable_surface_play_effects(long index, long breakable_index, s_surface_shatter_event const *input, long surface_index);
extern byte *g_breakable_surface_state;

static __forceinline long long_clamp_to_range(long value, long minimum, long maximum)
{
    long result;
    if (value < minimum)
        result = minimum;
    else if (value > maximum)
        result = maximum;
    else
        result = value;
    return result;
}

/* Carries out what the host reports about a damage region of an object. The event data is the region, the
   permutation (a stage of its destruction) and the mode: 0 destroys the permutation, 1 only plays the effect
   that it has while its destruction is delayed. A permutation that is destroyed already is left alone. */
// @retail 0x9c910
bool c_damage_section_response_event_definition::v11(long entity_count, long const *entities, long data_size, void const *event_data)
{
    bool result = false;
    long object_index = simulation_entity_get_object(entities[0]);
    if (object_index != NONE)
    {
        byte *object = (byte *)((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
        byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
        long damage_index = *(long *)(definition + 0x38);
        if (damage_index != NONE)
        {
            byte *region_flags = object + *(short *)(object + 0x122);
            long const *event = (long const *)event_data;
            long region_index = event[0];
            if (region_index >= 0 && region_index < (long)((dword)(*(short *)(object + 0x120)) / 8))
            {
                byte *damage = g_tag_instances[damage_index & 0xffff].bytes;
                if (*(long *)(damage + 0x60) > 0)
                {
                    byte *region = *(byte **)(*(byte **)(damage + 0x64) + 0xc0) + region_index * 0x38;
                    /* From here on event_data holds the permutation index, to match the original's code. */
                    long permutation_index = event[1];
                    event_data = (void const *)permutation_index;
                    if (permutation_index >= 0 && permutation_index < *(long *)(region + 0xc))
                    {
                        if (long_clamp_to_range(event[2], 0, 1) == event[2])
                        {
                            long permutation_bit = event[1];
                            if (!(*(word *)(region_flags + region_index * 8) & (1 << permutation_bit)))
                            {
                                if (event[2] != 1 || *(long *)(*(byte **)(region + 0x10) + permutation_bit * 0x50 + 0x34) != NONE)
                                {
                                    damage_apply_remote_permutation(region_index, object_index, (long)event_data, event[2]);
                                    result = true;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return result;
}

/* The damage that broke a surface, laid out as breakable_surface_play_effects reads it: the damage effect
   tag, the location, the position and the direction. */
struct s_surface_break_parameters
{
    long definition_index;
    byte field_4[0x18];
    long leaf_index;
    long cluster_and_bsp;
    byte field_24[0xc];
    vector3f position;
    vector3f direction;
    byte field_48[0x34];
    short material_index;
    byte field_7e[10];
};

/* Plays the effects of a breakable surface that broke on the host. The surface itself is not changed here:
   which surfaces are left comes with the entity of their group. */
// @retail 0x9cca0
bool c_breakable_surface_damage_event_definition::v11(long entity_count, long const *entities, long data_size, void const *event_data)
{
    byte const *event = (byte const *)event_data;
    if (cache_tag_get_in_group(0x6a707421, *(long const *)(event + 0x30)))
    {
        s_surface_break_parameters damage;
        memset((byte *)&damage + 4, 0, 0x78);
        memset(damage.field_7e, 0, sizeof(damage.field_7e));
        damage.leaf_index = *(long const *)(event + 0xc);
        damage.cluster_and_bsp = *(long const *)(event + 0x10);
        damage.position = *(vector3f const *)(event + 0x24);
        damage.material_index = -1;
        damage.definition_index = *(long const *)(event + 0x30);
        damage.direction = *(vector3f const *)(event + 0x18);
        if (*g_breakable_surface_state && damage.definition_index != NONE)
            breakable_surface_play_effects(*(long const *)event, *(long const *)(event + 4), (s_surface_shatter_event const *)&damage, *(long const *)(event + 8));
    }
    return false;
}

/* What a melee attack hit, with the layout of s_unit_melee_hit. */
struct s_melee_event_hit
{
    long object_index;
    long breakable_index;
    long instance_index;
    long bsp_surface_index;
    short material_index;
    byte field_12[2];
    real scale;
    byte damage_kind;
};
struct s_melee_attacker_view
{
    byte field_0[0x10a];
    struct s_melee_attacker_flags
    {
        word field_0 : 1;
        word field_1 : 1;
        word is_body_depleted : 1;
        word field_3 : 13;
    } vitality_state;
};

struct s_unit_melee_hit;
void __stdcall unit_apply_melee_damage(long unit_index, long definition_index, s_unit_melee_hit const *hit);
bool breakable_surface_has_slot(long owner_index, long entry_index, long slot);
extern short g_surface_material_none;

/* Does the damage of the melee attack that a client reports for the unit of one of its players. The
   entities are the attacker and the object that was hit, if any. A breakable surface that does not exist
   counts as no hit, an unknown material as none, and an unknown kind of damage (0x2a and up in the low six
   bits) as kind 0. Only a biped whose body is not depleted can attack. */
// @retail 0x9f880
bool c_unit_melee_damage_event_definition::v11(long entity_count, long const *entities, long data_size, void const *event_data)
{
    long attacker_index = simulation_entity_get_object(entities[0]);
    long target_index = simulation_entity_get_object(entities[1]);
    byte const *event = (byte const *)event_data;
    long breakable_slot = *(long const *)(event + 4);
    long owner_index = *(long const *)(event + 8);
    long surface_index = *(long const *)(event + 0xc);
    if (breakable_slot != NONE && !breakable_surface_has_slot(owner_index, surface_index, breakable_slot))
    {
        breakable_slot = NONE;
        owner_index = NONE;
        surface_index = NONE;
    }
    byte kind_and_modifier = event[0x18];
    if ((kind_and_modifier & 0x3f) >= 0x2a)
        kind_and_modifier &= 0xc0;
    /* Written this way to match the original's code. */
    struct s_melee_material_index { signed short material_index : 16; };
    s_melee_material_index material;
    material.material_index = *(short const *)(event + 0x10);
    byte *material_definition = 0;
    if (material.material_index != -1 && material.material_index >= 0 && material.material_index < *(long *)((byte *)g_globals_tag + 0x150))
        material_definition = *(byte **)((byte *)g_globals_tag + 0x154) + material.material_index * 0xb4;
    if (!material_definition)
        material.material_index = g_surface_material_none;
    if (attacker_index != NONE)
    {
        byte *attacker = (byte *)((s_object_header *)g_object_headers->data)[attacker_index & 0xffff].object;
        if (attacker[0xaa] == 0 && !TEST_FIELD_BIT(((s_melee_attacker_view *)attacker)->vitality_state.is_body_depleted) &&
            (target_index != NONE || breakable_slot != NONE) && cache_tag_get_in_group(0x6a707421, *(long const *)event))
        {
            s_melee_event_hit hit;
            hit.object_index = target_index;
            hit.breakable_index = breakable_slot;
            hit.instance_index = owner_index;
            hit.bsp_surface_index = surface_index;
            hit.material_index = material.material_index;
            hit.scale = *(real const *)(event + 0x14);
            hit.damage_kind = kind_and_modifier;
            unit_apply_melee_damage(attacker_index, *(long const *)event, (s_unit_melee_hit const *)&hit);
        }
    }
    return false;
}

struct s_damage_report;
point3f *object_get_world_position(long object_index, point3f *result);
void object_mark_shield_depleted(long object_index);
void damage_apply_aftermath(s_damage_report const *report, long object_index);
void __stdcall biped_on_death(long biped_object_index, long object_index, point3f const *point, bool knocked);

/* The report that damage_apply_aftermath reads, with the layout of s_damage_report. */
struct s_damage_aftermath_report
{
    byte damage_kind;
    byte field_1[3];
    dword flags;
    long definition_index;
    long attacker_index;
    long owner_object_index;
    short owner_team;
    byte field_16[2];
    vector3f direction;
    point3f origin;
    real field_30;
    real scale;
    real feedback_scale;
    long reaction_animation_index;
    short node_index;
    byte field_42[2];
    real body_damage;
    real shield_damage;
    real distance;
    dword reaction_type;
};

/* The data of a damage aftermath event. The attacker is the slot of a player, 0 to 15, or -1. In flags, 2
   says that the shield was depleted and 0x80 that the hit was on a lethal region. */
struct s_damage_aftermath_payload
{
    long definition_index;
    byte field_4[4];
    short attacker_slot_index;
    byte has_direction;
    byte field_b;
    vector3f direction;
    real scale;
    real feedback_scale;
    dword flags;
    real shield_damage;
    real body_damage;
    short reaction_animation_index;
    short node_index;
    dword reaction_type;
    byte damage_kind;
};

/* Does what follows the damage that an object took on the host. The salt and the team of the attacking
   player are looked up here, as the event only has the player's slot. A biped that was hit on a lethal
   region is given to biped_on_death, with the node that was hit and the direction of the damage. */
// @retail 0x9c610
bool c_damage_aftermath_event_definition::v11(long entity_count, long const *entities, long data_size, void const *event_data)
{
    bool result = false;
    long object_index = simulation_entity_get_object(entities[0]);
    long source_object_index = simulation_entity_get_object(entities[1]);
    if (object_index != NONE)
    {
        s_damage_aftermath_payload const *input = (s_damage_aftermath_payload const *)event_data;
        long player_index = NONE;
        long team_index = NONE;
        short attacker_slot = input->attacker_slot_index;
        if (attacker_slot != -1)
        {
            long player_slot = attacker_slot;
            if (player_slot != NONE && player_slot >= 0 && player_slot < g_player_records->high_water_index)
            {
                byte *player = g_player_records->data + player_slot * g_player_records->size;
                short salt = *(short *)player;
                if (salt)
                {
                    player_index = ((long)salt << 16) | player_slot;
                    team_index = *(char *)(player + 0xc0);
                }
            }
        }
        if (cache_tag_get_in_group(0x6a707421, input->definition_index))
        {
            short team = (short)team_index;
            s_damage_aftermath_report report;
            memset(&report, 0, sizeof(report));
            report.owner_object_index = source_object_index;
            report.attacker_index = player_index;
            report.owner_team = team;
            report.definition_index = input->definition_index;
            if (input->has_direction)
                report.direction = input->direction;
            report.flags = input->flags;
            report.scale = input->scale;
            report.feedback_scale = input->feedback_scale;
            report.reaction_type = input->reaction_type;
            report.reaction_animation_index = input->reaction_animation_index;
            report.body_damage = input->body_damage;
            report.node_index = input->node_index;
            report.shield_damage = input->shield_damage;
            report.damage_kind = input->damage_kind;
            report.field_30 = 0.0f;
            object_get_world_position(object_index, &report.origin);
            report.distance = 0.0f;
            if (input->flags & 2)
                object_mark_shield_depleted(object_index);
            damage_apply_aftermath((s_damage_report const *)&report, object_index);
            if (g_object_headers->data[(object_index & 0xffff) * 12 + 3] == 0 && (input->flags & 0x80))
                biped_on_death(object_index, input->node_index, (point3f const *)&input->direction, false);
        }
        result = true;
    }
    return result;
}

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
void __stdcall hud_message_show_item_pickup(long definition_index, long player_index);
void __stdcall hud_message_item_announce_single(long definition_index, long player_index);
void __stdcall hud_message_item_announce_quantity(long player_index, long definition_index, short count);
void equipment_play_tag_pickup_sound(long equipment_definition_index);
long sound_play_nonspatial(real scale, long tag_index);
void player_request_shield_overcharge_flash(long player_index);
void player_request_camouflage_flash(long player_index);
void player_request_healing_flash(long player_index);
void teleporter_display_blocked_message(long player_index);

/* Shows a local player the message of a pickup by the player's unit and plays its sound. The event data
   starts with the kind: 0 a weapon, 1 ammunition, 2 a grenade, 3 equipment that acts at once, which also
   makes the screen flash, and 4 no item but a teleporter whose exit is blocked. The tag of the item is at
   +4 and the number of rounds at +8. */
// @retail 0x9ffa0
bool c_unit_pickup_event_definition::v11(long entity_count, long const *entities, long data_size, void const *event_data)
{
    long unit_index = simulation_entity_get_object(entities[0]);
    if (unit_index != NONE)
    {
        byte *unit = (byte *)object_try_get(unit_index, 3);
        if (unit && *(long *)(unit + 0x13c) != NONE)
        {
            unit = (byte *)object_try_get(unit_index, 3);
            long player_index = NONE;
            if (unit)
                player_index = *(long *)(unit + 0x13c);
            long local_index = *(short *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x28);
            if (local_index != NONE)
            {
                byte const *event = (byte const *)event_data;
                                if (*(short const *)event == 4 || (*(long const *)(event + 4) != NONE && cache_tag_get_in_group(0x6974656d, *(long const *)(event + 4))))
                {
                    switch (*(short const *)event)
                    {
                    case 0:
                        hud_message_show_item_pickup(*(long const *)(event + 4), local_index);
                        break;
                    case 2:
                        hud_message_item_announce_single(*(long const *)(event + 4), local_index);
                        equipment_play_tag_pickup_sound(*(long const *)(event + 4));
                        break;
                    case 1:
                    {
                        byte *item_definition = g_tag_instances[*(long const *)(event + 4) & 0xffff].bytes;
                        if ((1 << item_definition[0]) & 4)
                        {
                            long pickup_sound_index = *(long *)(item_definition + 0x268);
                            if (pickup_sound_index != NONE)
                                sound_play_nonspatial(1.0f, pickup_sound_index);
                        }
                        else
                            equipment_play_tag_pickup_sound(*(long const *)(event + 4));
                        hud_message_item_announce_quantity(local_index, *(long const *)(event + 4), *(short const *)(event + 8));
                        break;
                    }
                    case 3:
                    {
                        byte *equipment_definition = g_tag_instances[*(long const *)(event + 4) & 0xffff].bytes;
                        short equipment_kind = *(short *)(equipment_definition + 0x12c);
                        byte *receiving_unit = (byte *)((s_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
                        long receiving_player_index = *(long *)(receiving_unit + 0x13c);
                        if (equipment_kind == 2)
                            player_request_shield_overcharge_flash(receiving_player_index);
                        else if (equipment_kind == 5)
                            player_request_healing_flash(receiving_player_index);
                        else if (equipment_kind == 3)
                            player_request_camouflage_flash(receiving_player_index);
                        equipment_play_tag_pickup_sound(*(long const *)(event + 4));
                        hud_message_show_item_pickup(*(long const *)(event + 4), local_index);
                        break;
                    }
                    case 4:
                    {
                        byte *blocked_unit = (byte *)((s_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
                        long blocked_player_index = *(long *)(blocked_unit + 0x13c);
                        if (blocked_player_index != NONE)
                            teleporter_display_blocked_message(blocked_player_index);
                        break;
                    }
                    }
                }
            }
        }
    }
    return false;
}
