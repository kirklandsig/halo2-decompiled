// @flags /O1 /Oi /arch:SSE /Gr
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_dispatch.h"
#include <string.h>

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


void unit_describe_held_weapons(long arg_1, s_unit_weapon_hands *arg_2);
short unit_get_selected_grenade_type(long arg_1);
short unit_grenades_left_of_type(long arg_1, short arg_2);
short unit_current_magnification_step(long arg_1);
long unit_inventory_weapon_index(long arg_1, short arg_2);
bool weapon_can_zoom(long arg_1);
bool game_engine_player_has_motion_sensor(long arg_1);
bool game_engine_player_has_shields(long arg_1);
real unit_camouflage_get_spent_fraction(long arg_1);
long new_hud_get_unit_layout(s_new_hud_unit_definition const *arg_1, char arg_2);
long new_hud_get_seat_layout(s_new_hud_seat_table const *arg_1, short arg_2, char arg_3);
void new_hud_status_set_weapon(long arg_1, long *arg_3, s_hud_weapon_record *arg_2);
short unit_find_unstowable_weapon_slot(long arg_1);
long unit_find_unused_weapon(long arg_1);
void new_hud_status_set_target_flags(long arg_1, s_hud_target_status_view *arg_2);
bool game_engine_is_active(void);
bool game_engine_is_team_game(void);
bool game_engine_build_score_display(long arg_1, s_player_score_display *arg_2);
void unicode_string_copy(word *arg_1, word const *arg_2, long arg_3);
long voice_get_recent_talker(long arg_1);
bool game_has_two_players(void);
long player_get_index(long arg_1);

#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* fills the hud status record for a player: the unit, its seat in its parent and the weapons, then the
   score display */
// @retail 0x13992a
void hud_player_status_build(byte *arg_1, long arg_2)
{
    memset(arg_1, 0, 0x270);
    *(long *)(arg_1 + 0) = NONE;
    *(long *)(arg_1 + 4) = NONE;
    *(long *)(arg_1 + 8) = NONE;
    *(long *)(arg_1 + 0xc) = NONE;
    *(long *)(arg_1 + 0x10) = NONE;
    *(long *)(arg_1 + 0x14) = NONE;
    *(long *)(arg_1 + 0x18) = NONE;
    long local_1 = player_get_index(arg_2);
    if (local_1 != NONE)
    {
        byte const *local_2 = g_player_records->data + (local_1 & 0xffff) * 0x21c;
        if (*(long *)(local_2 + 0x2c) != NONE)
        {
            byte const *local_3 = (byte const *)OBJECT_DATUM_GET(*(long *)(local_2 + 0x2c));
            /* the unit again, as a second view for the parent lookup (the parent is read twice, as retail) */
            byte const *unit = (byte const *)OBJECT_DATUM_GET(*(long *)(local_2 + 0x2c));
            s_unit_weapon_hands local_4;
            bool local_5 = false;
            unit_describe_held_weapons(*(long *)(local_2 + 0x2c), &local_4);
            arg_1[0x1c] = true;
            *(long *)(arg_1 + 0x20) = *(long *)(local_3 + 0x1e4);
            *(long *)(arg_1 + 0x24) = *(long *)(local_3 + 0x1e8);
            *(long *)(arg_1 + 0x28) = *(long *)(local_3 + 0xec);
            *(long *)(arg_1 + 0x2c) = *(long *)(local_3 + 0xf0);
            *(short *)(arg_1 + 0x36) = unit_get_selected_grenade_type(*(long *)(local_2 + 0x2c));
            *(short *)(arg_1 + 0x34) = unit_grenades_left_of_type(*(long *)(local_2 + 0x2c), unit_get_selected_grenade_type(*(long *)(local_2 + 0x2c)));
            arg_1[0x30] = local_4.one;
            arg_1[0x31] = local_4.two;
            *(short *)(arg_1 + 0x3c) = unit_current_magnification_step(*(long *)(local_2 + 0x2c));
            arg_1[0x32] = local_4.seat_allows;
            *(short *)(arg_1 + 0x38) = unit_grenades_left_of_type(*(long *)(local_2 + 0x2c), 0);
            *(short *)(arg_1 + 0x3a) = unit_grenades_left_of_type(*(long *)(local_2 + 0x2c), 1);
            *(short *)(arg_1 + 0x1e) = *(short *)(local_3 + 0x10a);
            arg_1[0x3e] = false;
            if (*(short *)(arg_1 + 0x3c) != NONE && unit_inventory_weapon_index(*(long *)(local_2 + 0x2c),
                (short)*(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(local_2 + 0x2c)) + 0x212)) != NONE)
            {
                if (!weapon_can_zoom(unit_inventory_weapon_index(*(long *)(local_2 + 0x2c),
                    (short)*(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(local_2 + 0x2c)) + 0x212))))
                    arg_1[0x3e] = true;
            }
            arg_1[0x3f] = game_engine_player_has_motion_sensor(local_1);
            arg_1[0x40] = game_engine_player_has_shields(local_1);
            *(real *)(arg_1 + 0x44) = unit_camouflage_get_spent_fraction(*(long *)(local_2 + 0x2c));
            *(long *)arg_1 = new_hud_get_unit_layout((s_new_hud_unit_definition const *)g_tag_instances[*(long *)local_3 & 0xffff].bytes,
                g_current_game_options->state == 2);
            if (*(long *)(local_3 + 0x14) != NONE && *(short *)(local_3 + 0x1fc) != NONE)
            {
                byte const *local_7 = (byte const *)OBJECT_DATUM_GET(*(long *)(unit + 0x14));
                byte const *local_8 = g_tag_instances[*(long *)local_7 & 0xffff].bytes;
                byte const *local_9 = *(byte *const *)(local_8 + 0x1cc) + *(short *)(local_3 + 0x1fc) * 0xb0;
                arg_1[0x48] = true;
                *(long *)(arg_1 + 4) = new_hud_get_seat_layout((s_new_hud_seat_table const *)g_tag_instances[*(long *)local_7 & 0xffff].bytes,
                    *(short *)(local_3 + 0x1fc), g_current_game_options->state == 2);
                if (!(bool)((*(dword *)local_9 >> 5) & 1)) local_5 = true;
                if ((bool)((*(dword *)local_9 >> 3) & 1))
                {
                    long local_10 = unit_inventory_weapon_index(*(long *)(local_3 + 0x14),
                        *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(local_3 + 0x14)) + 0x212));
                    if (local_10 == NONE)
                    {
                        long local_11 = *(long *)(local_7 + 0x10);
                        while (local_11 != NONE)
                        {
                            byte const *local_12 = (byte const *)OBJECT_DATUM_GET(local_11);
                            if ((bool)((*(dword *)(local_12 + 4) >> 26) & 1)
                                && ((1 << local_12[0xaa]) & 3)
                                && (bool)((*(dword *)(g_tag_instances[*(long *)local_12 & 0xffff].bytes + 0xbc) >> 26) & 1))
                            {
                                local_10 = unit_inventory_weapon_index(local_11, *(signed char *)(local_12 + 0x212));
                                if (local_10 != NONE) break;
                            }
                            local_11 = *(long *)(local_12 + 0xc);
                        }
                    }
                    if (local_10 != NONE)
                        new_hud_status_set_weapon(local_10, (long *)(arg_1 + 8), (s_hud_weapon_record *)(arg_1 + 0x50));
                }
            }
            if (!local_5)
            {
                if (unit_inventory_weapon_index(*(long *)(local_2 + 0x2c),
                    *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(local_2 + 0x2c)) + 0x212)) != NONE)
                {
                    new_hud_status_set_weapon(unit_inventory_weapon_index(*(long *)(local_2 + 0x2c),
                        *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(local_2 + 0x2c)) + 0x212)),
                        (long *)(arg_1 + 0xc), (s_hud_weapon_record *)(arg_1 + 0x88));
                }
                if (unit_inventory_weapon_index(*(long *)(local_2 + 0x2c),
                    *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(local_2 + 0x2c)) + 0x213)) != NONE)
                {
                    new_hud_status_set_weapon(unit_inventory_weapon_index(*(long *)(local_2 + 0x2c),
                        *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(local_2 + 0x2c)) + 0x213)),
                        (long *)(arg_1 + 0x10), (s_hud_weapon_record *)(arg_1 + 0xc0));
                }
                if (unit_inventory_weapon_index(*(long *)(local_2 + 0x2c),
                    *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(local_2 + 0x2c)) + 0x213)) != NONE)
                {
                    new_hud_status_set_weapon(unit_inventory_weapon_index(*(long *)(local_2 + 0x2c),
                        *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(local_2 + 0x2c)) + 0x213)),
                        (long *)(arg_1 + 0x10), (s_hud_weapon_record *)(arg_1 + 0xc0));
                }
            }
            long local_13 = unit_find_unstowable_weapon_slot(*(long *)(local_2 + 0x2c));
            long local_14 = unit_find_unused_weapon(*(long *)(local_2 + 0x2c));
            if (local_13 != NONE)
            {
                long local_15 = NONE;
                local_14 = NONE;
                for (long local_16 = 0; local_16 < 4; local_16++)
                {
                    if (local_16 != local_13 && *(long *)(local_3 + 0x218 + local_16 * 4) != NONE
                        && *(long *)(local_3 + 0x228 + local_16 * 4) > local_15)
                    {
                        local_15 = *(long *)(local_3 + 0x228 + local_16 * 4);
                        local_14 = *(long *)(local_3 + 0x218 + local_16 * 4);
                    }
                }
            }
            if (!local_5 && local_14 != NONE)
                new_hud_status_set_weapon(local_14, (long *)(arg_1 + 0x14), (s_hud_weapon_record *)(arg_1 + 0xf8));
            new_hud_status_set_target_flags(*(long *)(local_2 + 0x2c), (s_hud_target_status_view *)arg_1);
        }
        if (game_engine_is_active())
        {
            byte const *local_17 = *(byte **)(g_tag_instances[*(long *)((byte *)g_globals_tag + 0x16c) & 0xffff].bytes + 0xc);
            arg_1[0x131] = 2 + (game_engine_is_team_game() ? 1 : 0);
            s_player_score_display local_18;
            if (game_engine_build_score_display(arg_2, &local_18))
            {
                arg_1[0x130] = true;
                *(long *)(arg_1 + 0x18) = *(long *)(local_17 + 0x544);
                arg_1[0x174] = local_18.timer;
                unicode_string_copy((word *)(arg_1 + 0x176), local_18.timer_text, 8);
                arg_1[0x132] = local_18.teams;
                arg_1[0x133] = local_18.leading;
                arg_1[0x1d0] = local_18.rival;
                arg_1[0x21c] = local_18.charge;
                *(real *)(arg_1 + 0x220) = local_18.charge_fraction;
                unicode_string_copy((word *)(arg_1 + 0x134), local_18.name, 0x20);
                *(color3f *)(arg_1 + 0x18c) = local_18.color;
                *(long *)(arg_1 + 0x188) = local_18.player_index;
                unicode_string_copy((word *)(arg_1 + 0x1bc), local_18.score_text, 8);
                *(real *)(arg_1 + 0x1cc) = !local_18.limit ? (real)local_18.score / (real)MAX(local_18.score, MAX(local_18.rival_score, 1))
                    : (real)local_18.score / (real)local_18.limit;
                if (local_18.rival)
                {
                    *(color3f *)(arg_1 + 0x1d8) = local_18.rival_color;
                    *(long *)(arg_1 + 0x1d4) = local_18.rival_index;
                    unicode_string_copy((word *)(arg_1 + 0x208), local_18.rival_text, 8);
                    *(real *)(arg_1 + 0x218) = !local_18.limit ? (real)local_18.rival_score / (real)MAX(local_18.score, MAX(local_18.rival_score, 1))
                    : (real)local_18.rival_score / (real)local_18.limit;
                }
                *(long *)(arg_1 + 0x22c) = local_18.zone_count;
                for (long local_20 = 0; local_20 < *(long *)(arg_1 + 0x22c); local_20++)
                {
                    *(dword *)(arg_1 + 0x230 + local_20 * 4) = local_18.zone_colors[local_20];
                    *(real *)(arg_1 + 0x250 + local_20 * 4) = local_18.zone_progress[local_20];
                }
            }
            else arg_1[0x130] = false;
            *(long *)(arg_1 + 0x228) = voice_get_recent_talker(arg_2);
            arg_1[0x224] = *(long *)(arg_1 + 0x228) != NONE;
        }
        else
        {
            memset(arg_1 + 0x130, 0, 0x140);
            arg_1[0x130] = true;
            arg_1[0x131] = game_has_two_players() ? 1 : 0;
        }
    }
}
