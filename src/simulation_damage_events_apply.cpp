#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "event_definitions.h"
#include <string.h>

// @flags /O2 /arch:SSE /Gr

__declspec(noinline) void *cache_tag_get_in_group(long arg_0, long arg_1);
void damage_apply_remote_permutation(long region_index, long object_index, long permutation_index, long mode);
struct s_surface_shatter_event;
void __stdcall breakable_surface_play_effects(long arg_0, long arg_1, s_surface_shatter_event const *arg_2, long arg_3);
extern byte *g_breakable_surface_state;

static __forceinline long long_clamp_to_range(long arg_0, long arg_1, long arg_2)
{
    long local_0;
    if (arg_0 < arg_1)
        local_0 = arg_1;
    else if (arg_0 > arg_2)
        local_0 = arg_2;
    else
        local_0 = arg_0;
    return local_0;
}

/* applies a section response event to an object: when the event names a valid region and an intact
   permutation of it (for mode 1, one with an effect), destroys that permutation through damage_apply_remote_permutation */
// @retail 0x9c910
bool c_damage_section_response_event_definition::v11(long arg_0, long const *arg_1, long arg_2, void const *arg_3)
{
    bool result = false;
    long object_index = simulation_entity_get_object(arg_1[0]);
    if (object_index != NONE)
    {
        byte *object = (byte *)((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
        byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
        long damage_index = *(long *)(definition + 0x38);
        if (damage_index != NONE)
        {
            byte *region_flags = object + *(short *)(object + 0x122);
            long const *event = (long const *)arg_3;
            long region_index = event[0];
            if (region_index >= 0 && region_index < (long)((dword)(*(short *)(object + 0x120)) / 8))
            {
                byte *damage = g_tag_instances[damage_index & 0xffff].bytes;
                if (*(long *)(damage + 0x60) > 0)
                {
                    byte *region = *(byte **)(*(byte **)(damage + 0x64) + 0xc0) + region_index * 0x38;
                    /* the event pointer parameter carries the permutation index from here on */
                    long permutation_index = event[1];
                    arg_3 = (void const *)permutation_index;
                    if (permutation_index >= 0 && permutation_index < *(long *)(region + 0xc))
                    {
                        if (long_clamp_to_range(event[2], 0, 1) == event[2])
                        {
                            long permutation_bit = event[1];
                            if (!(*(word *)(region_flags + region_index * 8) & (1 << permutation_bit)))
                            {
                                if (event[2] != 1 || *(long *)(*(byte **)(region + 0x10) + permutation_bit * 0x50 + 0x34) != NONE)
                                {
                                    damage_apply_remote_permutation(region_index, object_index, (long)arg_3, event[2]);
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

// @retail 0x9cca0
bool c_breakable_surface_damage_event_definition::v11(long arg_0, long const *arg_1, long arg_2, void const *arg_3)
{
    byte const *local_0 = (byte const *)arg_3;
    if (cache_tag_get_in_group(0x6a707421, *(long const *)(local_0 + 0x30)))
    {
        s_surface_break_parameters local_1;
        memset((byte *)&local_1 + 4, 0, 0x78);
        memset(local_1.field_7e, 0, sizeof(local_1.field_7e));
        local_1.leaf_index = *(long const *)(local_0 + 0xc);
        local_1.cluster_and_bsp = *(long const *)(local_0 + 0x10);
        local_1.position = *(vector3f const *)(local_0 + 0x24);
        local_1.material_index = -1;
        local_1.definition_index = *(long const *)(local_0 + 0x30);
        local_1.direction = *(vector3f const *)(local_0 + 0x18);
        if (*g_breakable_surface_state && local_1.definition_index != NONE)
            breakable_surface_play_effects(*(long const *)local_0, *(long const *)(local_0 + 4), (s_surface_shatter_event const *)&local_1, *(long const *)(local_0 + 8));
    }
    return false;
}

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
void __stdcall unit_apply_melee_damage(long arg_0, long arg_1, s_unit_melee_hit const *arg_2);
bool breakable_surface_has_slot(long arg_0, long arg_1, long arg_2);
extern short g_surface_material_none;

// @retail 0x9f880
bool c_unit_melee_damage_event_definition::v11(long arg_0, long const *arg_1, long arg_2, void const *arg_3)
{
    long local_0 = simulation_entity_get_object(arg_1[0]);
    long local_1 = simulation_entity_get_object(arg_1[1]);
    byte const *local_2 = (byte const *)arg_3;
    long local_3 = *(long const *)(local_2 + 4);
    long local_4 = *(long const *)(local_2 + 8);
    long local_5 = *(long const *)(local_2 + 0xc);
    if (local_3 != NONE && !breakable_surface_has_slot(local_4, local_5, local_3))
    {
        local_3 = NONE;
        local_4 = NONE;
        local_5 = NONE;
    }
    byte local_6 = local_2[0x18];
    if ((local_6 & 0x3f) >= 0x2a)
        local_6 &= 0xc0;
    struct s_melee_material_index { signed short material_index : 16; };
    s_melee_material_index local_7;
    local_7.material_index = *(short const *)(local_2 + 0x10);
    byte *local_8 = 0;
    if (local_7.material_index != -1 && local_7.material_index >= 0 && local_7.material_index < *(long *)((byte *)g_globals_tag + 0x150))
        local_8 = *(byte **)((byte *)g_globals_tag + 0x154) + local_7.material_index * 0xb4;
    if (!local_8)
        local_7.material_index = g_surface_material_none;
    if (local_0 != NONE)
    {
        byte *local_9 = (byte *)((s_object_header *)g_object_headers->data)[local_0 & 0xffff].object;
        if (local_9[0xaa] == 0 && !TEST_FIELD_BIT(((s_melee_attacker_view *)local_9)->vitality_state.is_body_depleted) &&
            (local_1 != NONE || local_3 != NONE) && cache_tag_get_in_group(0x6a707421, *(long const *)local_2))
        {
            s_melee_event_hit local_10;
            local_10.object_index = local_1;
            local_10.breakable_index = local_3;
            local_10.instance_index = local_4;
            local_10.bsp_surface_index = local_5;
            local_10.material_index = local_7.material_index;
            local_10.scale = *(real const *)(local_2 + 0x14);
            local_10.damage_kind = local_6;
            unit_apply_melee_damage(local_0, *(long const *)local_2, (s_unit_melee_hit const *)&local_10);
        }
    }
    return false;
}

struct s_damage_report;
point3f *object_get_world_position(long arg_0, point3f *arg_1);
void object_mark_shield_depleted(long arg_0);
void damage_apply_aftermath(s_damage_report const *arg_0, long arg_1);
void __stdcall biped_on_death(long arg_1, long arg_2, point3f const *arg_0, bool arg_3);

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

// @retail 0x9c610
bool c_damage_aftermath_event_definition::v11(long arg_0, long const *arg_1, long arg_2, void const *arg_3)
{
    bool local_0 = false;
    long local_1 = simulation_entity_get_object(arg_1[0]);
    long local_2 = simulation_entity_get_object(arg_1[1]);
    if (local_1 != NONE)
    {
        s_damage_aftermath_payload const *input = (s_damage_aftermath_payload const *)arg_3;
        long local_4 = NONE;
        long local_5 = NONE;
        short local_6 = input->attacker_slot_index;
        if (local_6 != -1)
        {
            long local_7 = local_6;
            if (local_7 != NONE && local_7 >= 0 && local_7 < g_player_records->high_water_index)
            {
                byte *local_8 = g_player_records->data + local_7 * g_player_records->size;
                short local_9 = *(short *)local_8;
                if (local_9)
                {
                    local_4 = ((long)local_9 << 16) | local_7;
                    local_5 = *(char *)(local_8 + 0xc0);
                }
            }
        }
        if (cache_tag_get_in_group(0x6a707421, input->definition_index))
        {
            short local_11 = (short)local_5;
            s_damage_aftermath_report local_10;
            memset(&local_10, 0, sizeof(local_10));
            local_10.owner_object_index = local_2;
            local_10.attacker_index = local_4;
            local_10.owner_team = local_11;
            local_10.definition_index = input->definition_index;
            if (input->has_direction)
                local_10.direction = input->direction;
            local_10.flags = input->flags;
            local_10.scale = input->scale;
            local_10.feedback_scale = input->feedback_scale;
            local_10.reaction_type = input->reaction_type;
            local_10.reaction_animation_index = input->reaction_animation_index;
            local_10.body_damage = input->body_damage;
            local_10.node_index = input->node_index;
            local_10.shield_damage = input->shield_damage;
            local_10.damage_kind = input->damage_kind;
            local_10.field_30 = 0.0f;
            object_get_world_position(local_1, &local_10.origin);
            local_10.distance = 0.0f;
            if (input->flags & 2)
                object_mark_shield_depleted(local_1);
            damage_apply_aftermath((s_damage_report const *)&local_10, local_1);
            if (g_object_headers->data[(local_1 & 0xffff) * 12 + 3] == 0 && (input->flags & 0x80))
                biped_on_death(local_1, input->node_index, (point3f const *)&input->direction, false);
        }
        local_0 = true;
    }
    return local_0;
}

struct s_object;
s_object *object_try_get(long arg_0, dword arg_1);
void __stdcall hud_message_show_item_pickup(long arg_0, long arg_1);
void __stdcall hud_message_item_announce_single(long arg_0, long arg_1);
void __stdcall hud_message_item_announce_quantity(long player_index, long definition_index, short count);
void equipment_play_tag_pickup_sound(long arg_0);
long sound_play_nonspatial(real arg_0, long arg_1);
void player_request_shield_overcharge_flash(long arg_0);
void player_request_camouflage_flash(long arg_0);
void player_request_healing_flash(long arg_0);
void teleporter_display_blocked_message(long arg_0);

// @retail 0x9ffa0
bool c_unit_pickup_event_definition::v11(long arg_0, long const *arg_1, long arg_2, void const *arg_3)
{
    long local_0 = simulation_entity_get_object(arg_1[0]);
    if (local_0 != NONE)
    {
        byte *local_1 = (byte *)object_try_get(local_0, 3);
        if (local_1 && *(long *)(local_1 + 0x13c) != NONE)
        {
            local_1 = (byte *)object_try_get(local_0, 3);
            long local_2 = NONE;
            if (local_1)
                local_2 = *(long *)(local_1 + 0x13c);
            long local_3 = *(short *)(g_player_records->data + (local_2 & 0xffff) * 0x21c + 0x28);
            if (local_3 != NONE)
            {
                byte const *local_4 = (byte const *)arg_3;
                                if (*(short const *)local_4 == 4 || (*(long const *)(local_4 + 4) != NONE && cache_tag_get_in_group(0x6974656d, *(long const *)(local_4 + 4))))
                {
                    switch (*(short const *)local_4)
                    {
                    case 0:
                        hud_message_show_item_pickup(*(long const *)(local_4 + 4), local_3);
                        break;
                    case 2:
                        hud_message_item_announce_single(*(long const *)(local_4 + 4), local_3);
                        equipment_play_tag_pickup_sound(*(long const *)(local_4 + 4));
                        break;
                    case 1:
                    {
                        byte *local_7 = g_tag_instances[*(long const *)(local_4 + 4) & 0xffff].bytes;
                        if ((1 << local_7[0]) & 4)
                        {
                            long local_8 = *(long *)(local_7 + 0x268);
                            if (local_8 != NONE)
                                sound_play_nonspatial(1.0f, local_8);
                        }
                        else
                            equipment_play_tag_pickup_sound(*(long const *)(local_4 + 4));
                        hud_message_item_announce_quantity(local_3, *(long const *)(local_4 + 4), *(short const *)(local_4 + 8));
                        break;
                    }
                    case 3:
                    {
                        byte *local_9 = g_tag_instances[*(long const *)(local_4 + 4) & 0xffff].bytes;
                        short local_10 = *(short *)(local_9 + 0x12c);
                        byte *local_11 = (byte *)((s_object_header *)g_object_headers->data)[local_0 & 0xffff].object;
                        long local_12 = *(long *)(local_11 + 0x13c);
                        if (local_10 == 2)
                            player_request_shield_overcharge_flash(local_12);
                        else if (local_10 == 5)
                            player_request_healing_flash(local_12);
                        else if (local_10 == 3)
                            player_request_camouflage_flash(local_12);
                        equipment_play_tag_pickup_sound(*(long const *)(local_4 + 4));
                        hud_message_show_item_pickup(*(long const *)(local_4 + 4), local_3);
                        break;
                    }
                    case 4:
                    {
                        byte *local_13 = (byte *)((s_object_header *)g_object_headers->data)[local_0 & 0xffff].object;
                        long local_14 = *(long *)(local_13 + 0x13c);
                        if (local_14 != NONE)
                            teleporter_display_blocked_message(local_14);
                        break;
                    }
                    }
                }
            }
        }
    }
    return false;
}
