// @flags /O1 /Oi /arch:SSE /Gr
/* Builds the HUD for one local player from the unit, its seat and its weapons.
   The score, game timer and voice indicator can still appear when the player has no unit. */

#include "base_definitions.h"
#include "player_datum.h"
#include "unit_record.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_dispatch.h"
#include <string.h>

#include "hud_player_status.h"
#include "unit_object_type.h"
#include "unit_weapon_queries.h"
#include "weapons.h"
#include "game_engine_shared_rules.h"
#include "new_hud_unit_and_seat.h"
#include "new_hud_state_and_layouts.h"
#include "game_engine_state_queries.h"
#include "unicode_characters.h"
#include "game_engine_scoreboard.h"
#include "game_loop.h"
#include "local_player_lookup.h"

struct s_unit_weapon_hands
{
    byte unknown00[8];
    bool one;
    bool two;
    bool seat_allows;
    byte unknown0b;
};
struct s_hud_weapon_record;
struct s_hud_target_status_view;
struct s_new_hud_unit_definition;
struct s_new_hud_seat_table;
struct s_player_score_display
{
    long type;
    bool teams;
    byte unknown05[3];
    long limit;
    word name[32];
    bool timer;
    byte unknown4d;
    word timer_text[8];
    byte unknown5e[2];
    color3f color;
    bool leading;
    byte unknown6d[3];
    long player_index;
    long score;
    word score_text[8];
    bool rival;
    byte unknown89[3];
    long rival_index;
    color3f rival_color;
    long rival_score;
    word rival_text[8];
    bool charge;
    byte unknownb1[3];
    real charge_fraction;
    long zone_count;
    dword zone_colors[8];
    real zone_progress[8];
};

#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* The first seven entries select layouts for the unit, seat, four weapons and score display.
   A missing layout stays at NONE. Multiplayer uses the second unit and seat layouts when available. */
// @retail 0x13992a
void hud_player_status_build(byte *status, long local_player_index)
{
    memset(status, 0, 0x270);
    *(long *)(status + 0) = NONE;
    *(long *)(status + 4) = NONE;
    *(long *)(status + 8) = NONE;
    *(long *)(status + 0xc) = NONE;
    *(long *)(status + 0x10) = NONE;
    *(long *)(status + 0x14) = NONE;
    *(long *)(status + 0x18) = NONE;
    long player_handle = player_get_index(local_player_index);
    if (player_handle != NONE)
    {
        s_player_datum const *player = PLAYER_DATUM_AT(player_handle);
        if (player->unit_index != NONE)
        {
            s_unit_record const *unit_obj = (s_unit_record const *)((byte const *)OBJECT_DATUM_AT(player->unit_index));
            /* The parent lookup reads the unit again to match the original's code. */
            s_object_common_datum const *unit = (s_object_common_datum const *)((byte const *)OBJECT_DATUM_AT(player->unit_index));
            s_unit_weapon_hands hands;
            bool hide_personal_weapons = false;
            unit_describe_held_weapons(player->unit_index, &hands);
            status[0x1c] = true;
            *(long *)(status + 0x20) = unit_obj->primary_aim_strength_bits;
            *(long *)(status + 0x24) = unit_obj->secondary_aim_strength_bits;
            *(long *)(status + 0x28) = unit_obj->body_vitality_bits;
            *(long *)(status + 0x2c) = unit_obj->shield_vitality_bits;
            *(short *)(status + 0x36) = unit_get_selected_grenade_type(player->unit_index);
            *(short *)(status + 0x34) = unit_grenades_left_of_type(player->unit_index, unit_get_selected_grenade_type(player->unit_index));
            status[0x30] = hands.one;
            status[0x31] = hands.two;
            *(short *)(status + 0x3c) = unit_current_magnification_step(player->unit_index);
            status[0x32] = hands.seat_allows;
            *(short *)(status + 0x38) = unit_grenades_left_of_type(player->unit_index, 0);
            *(short *)(status + 0x3a) = unit_grenades_left_of_type(player->unit_index, 1);
            *(short *)(status + 0x1e) = unit_obj->signed_vitality_flags;
            status[0x3e] = false;
            if (*(short *)(status + 0x3c) != NONE && unit_inventory_weapon_index(player->unit_index,
                (short)*(signed char *)((byte const *)OBJECT_DATUM_AT(player->unit_index) + 0x212)) != NONE)
            {
                if (!weapon_can_zoom(unit_inventory_weapon_index(player->unit_index,
                    (short)*(signed char *)((byte const *)OBJECT_DATUM_AT(player->unit_index) + 0x212))))
                    status[0x3e] = true;
            }
            status[0x3f] = game_engine_player_has_motion_sensor(player_handle);
            status[0x40] = game_engine_player_has_shields(player_handle);
            *(real *)(status + 0x44) = unit_camouflage_get_spent_fraction(player->unit_index);
            *(long *)status = new_hud_get_unit_layout((s_new_hud_unit_definition const *)g_tag_instances[unit_obj->definition_index & 0xffff].bytes,
                g_current_game_options->state == 2);
            if (unit_obj->parent_index != NONE && unit_obj->parent_seat_index != NONE)
            {
                s_object_common_datum const *parent = (s_object_common_datum const *)((byte const *)OBJECT_DATUM_AT(unit->parent_index));
                byte const *parent_tag = g_tag_instances[parent->definition_index & 0xffff].bytes;
                byte const *seat = *(byte *const *)(parent_tag + 0x1cc) + unit_obj->parent_seat_index * 0xb0;
                status[0x48] = true;
                *(long *)(status + 4) = new_hud_get_seat_layout((s_new_hud_seat_table const *)g_tag_instances[parent->definition_index & 0xffff].bytes,
                    unit_obj->parent_seat_index, g_current_game_options->state == 2);
                /* Seat bit 5 permits personal weapon displays. Bit 3 adds the mounted weapon. */
                if (!(bool)((*(dword *)seat >> 5) & 1)) hide_personal_weapons = true;
                if ((bool)((*(dword *)seat >> 3) & 1))
                {
                    long mounted_weapon = unit_inventory_weapon_index(unit_obj->parent_index,
                        *(signed char *)((byte const *)OBJECT_DATUM_AT(unit_obj->parent_index) + 0x212));
                    /* A child unit can supply the weapon when the parent has none. */
                    if (mounted_weapon == NONE)
                    {
                        long child_index = parent->first_child_index;
                        while (child_index != NONE)
                        {
                            s_unit_record const *child = (s_unit_record const *)OBJECT_DATUM_AT(child_index);
                            if ((bool)((child->object_flags >> 26) & 1)
                                && ((1 << child->object_type) & 3)
                                && (bool)((*(dword *)(g_tag_instances[child->definition_index & 0xffff].bytes + 0xbc) >> 26) & 1))
                            {
                                mounted_weapon = unit_inventory_weapon_index(child_index, child->weapon_slots[0]);
                                if (mounted_weapon != NONE) break;
                            }
                            child_index = child->next_sibling_index;
                        }
                    }
                    if (mounted_weapon != NONE)
                        new_hud_status_set_weapon(mounted_weapon, (long *)(status + 8), (s_hud_weapon_record *)(status + 0x50));
                }
            }
            if (!hide_personal_weapons)
            {
                if (unit_inventory_weapon_index(player->unit_index,
                    *(signed char *)((byte const *)OBJECT_DATUM_AT(player->unit_index) + 0x212)) != NONE)
                {
                    new_hud_status_set_weapon(unit_inventory_weapon_index(player->unit_index,
                        *(signed char *)((byte const *)OBJECT_DATUM_AT(player->unit_index) + 0x212)),
                        (long *)(status + 0xc), (s_hud_weapon_record *)(status + 0x88));
                }
                if (unit_inventory_weapon_index(player->unit_index,
                    *(signed char *)((byte const *)OBJECT_DATUM_AT(player->unit_index) + 0x213)) != NONE)
                {
                    new_hud_status_set_weapon(unit_inventory_weapon_index(player->unit_index,
                        *(signed char *)((byte const *)OBJECT_DATUM_AT(player->unit_index) + 0x213)),
                        (long *)(status + 0x10), (s_hud_weapon_record *)(status + 0xc0));
                }
                /* The second hand is checked twice to match the original's code. */
                if (unit_inventory_weapon_index(player->unit_index,
                    *(signed char *)((byte const *)OBJECT_DATUM_AT(player->unit_index) + 0x213)) != NONE)
                {
                    new_hud_status_set_weapon(unit_inventory_weapon_index(player->unit_index,
                        *(signed char *)((byte const *)OBJECT_DATUM_AT(player->unit_index) + 0x213)),
                        (long *)(status + 0x10), (s_hud_weapon_record *)(status + 0xc0));
                }
            }
            long unstowable_slot = unit_find_unstowable_weapon_slot(player->unit_index);
            long spare_weapon = unit_find_unused_weapon(player->unit_index);
            /* If one weapon cannot be stowed, the HUD picks the last weapon readied in another slot. */
            if (unstowable_slot != NONE)
            {
                long latest_ready_time = NONE;
                spare_weapon = NONE;
                for (long slot = 0; slot < 4; slot++)
                {
                    if (slot != unstowable_slot && *(long *)((byte const *)unit_obj + 0x218 + slot * 4) != NONE
                        && *(long *)((byte const *)unit_obj + 0x228 + slot * 4) > latest_ready_time)
                    {
                        latest_ready_time = *(long *)((byte const *)unit_obj + 0x228 + slot * 4);
                        spare_weapon = *(long *)((byte const *)unit_obj + 0x218 + slot * 4);
                    }
                }
            }
            if (!hide_personal_weapons && spare_weapon != NONE)
                new_hud_status_set_weapon(spare_weapon, (long *)(status + 0x14), (s_hud_weapon_record *)(status + 0xf8));
            new_hud_status_set_target_flags(player->unit_index, (s_hud_target_status_view *)status);
        }
        if (game_engine_is_active())
        {
            byte const *multiplayer_globals = *(byte **)(g_tag_instances[g_globals_tag->index & 0xffff].bytes + 0xc);
            status[0x131] = 2 + (game_engine_is_team_game() ? 1 : 0);
            s_player_score_display display;
            if (game_engine_build_score_display(local_player_index, &display))
            {
                status[0x130] = true;
                *(long *)(status + 0x18) = *(long *)(multiplayer_globals + 0x544);
                status[0x174] = display.timer;
                unicode_string_copy((word *)(status + 0x176), display.timer_text, 8);
                status[0x132] = display.teams;
                status[0x133] = display.leading;
                status[0x1d0] = display.rival;
                status[0x21c] = display.charge;
                *(real *)(status + 0x220) = display.charge_fraction;
                unicode_string_copy((word *)(status + 0x134), display.name, 0x20);
                *(color3f *)(status + 0x18c) = display.color;
                *(long *)(status + 0x188) = display.player_index;
                unicode_string_copy((word *)(status + 0x1bc), display.score_text, 8);
                /* With no limit, both bars use the higher score as their scale, with a minimum of 1. */
                *(real *)(status + 0x1cc) = !display.limit ? (real)display.score / (real)MAX(display.score, MAX(display.rival_score, 1))
                    : (real)display.score / (real)display.limit;
                if (display.rival)
                {
                    *(color3f *)(status + 0x1d8) = display.rival_color;
                    *(long *)(status + 0x1d4) = display.rival_index;
                    unicode_string_copy((word *)(status + 0x208), display.rival_text, 8);
                    *(real *)(status + 0x218) = !display.limit ? (real)display.rival_score / (real)MAX(display.score, MAX(display.rival_score, 1))
                    : (real)display.rival_score / (real)display.limit;
                }
                *(long *)(status + 0x22c) = display.zone_count;
                for (long zone_index = 0; zone_index < *(long *)(status + 0x22c); zone_index++)
                {
                    *(dword *)(status + 0x230 + zone_index * 4) = display.zone_colors[zone_index];
                    *(real *)(status + 0x250 + zone_index * 4) = display.zone_progress[zone_index];
                }
            }
            else status[0x130] = false;
            *(long *)(status + 0x228) = voice_get_recent_talker(local_player_index);
            status[0x224] = *(long *)(status + 0x228) != NONE;
        }
        else
        {
            memset(status + 0x130, 0, 0x140);
            status[0x130] = true;
            status[0x131] = game_has_two_players() ? 1 : 0;
        }
    }
}
