// @flags /O1 /Oi /arch:SSE /Gr
/* Builds the HUD for one local player from the unit, its seat and its weapons.
   The score, game timer and voice indicator can still appear when the player has no unit. */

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

void unit_describe_held_weapons(long unit_index, s_unit_weapon_hands *hands);
short unit_get_selected_grenade_type(long unit_index);
short unit_grenades_left_of_type(long unit_index, short grenade_type);
short unit_current_magnification_step(long unit_index);
long unit_inventory_weapon_index(long unit_index, short slot);
bool weapon_can_zoom(long weapon_index);
bool game_engine_player_has_motion_sensor(long player_index);
bool game_engine_player_has_shields(long player_index);
real unit_camouflage_get_spent_fraction(long unit_index);
long new_hud_get_unit_layout(s_new_hud_unit_definition const *definition, char second);
long new_hud_get_seat_layout(s_new_hud_seat_table const *definition, short element_index, char second);
void new_hud_status_set_weapon(long object_index, long *definition_out, s_hud_weapon_record *record);
short unit_find_unstowable_weapon_slot(long unit_index);
long unit_find_unused_weapon(long unit_index);
void new_hud_status_set_target_flags(long object_index, s_hud_target_status_view *status);
bool game_engine_is_active(void);
bool game_engine_is_team_game(void);
bool game_engine_build_score_display(long local_player_index, s_player_score_display *display);
void unicode_string_copy(word *destination, word const *source, long maximum_count);
long voice_get_recent_talker(long local_player_index);
bool game_has_two_players(void);
long player_get_index(long local_player_index);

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
        byte const *player = g_player_records->data + (player_handle & 0xffff) * 0x21c;
        if (*(long *)(player + 0x2c) != NONE)
        {
            byte const *unit_obj = (byte const *)OBJECT_DATUM_GET(*(long *)(player + 0x2c));
            /* The parent lookup reads the unit again to match the original's code. */
            byte const *unit = (byte const *)OBJECT_DATUM_GET(*(long *)(player + 0x2c));
            s_unit_weapon_hands hands;
            bool hide_personal_weapons = false;
            unit_describe_held_weapons(*(long *)(player + 0x2c), &hands);
            status[0x1c] = true;
            *(long *)(status + 0x20) = *(long *)(unit_obj + 0x1e4);
            *(long *)(status + 0x24) = *(long *)(unit_obj + 0x1e8);
            *(long *)(status + 0x28) = *(long *)(unit_obj + 0xec);
            *(long *)(status + 0x2c) = *(long *)(unit_obj + 0xf0);
            *(short *)(status + 0x36) = unit_get_selected_grenade_type(*(long *)(player + 0x2c));
            *(short *)(status + 0x34) = unit_grenades_left_of_type(*(long *)(player + 0x2c), unit_get_selected_grenade_type(*(long *)(player + 0x2c)));
            status[0x30] = hands.one;
            status[0x31] = hands.two;
            *(short *)(status + 0x3c) = unit_current_magnification_step(*(long *)(player + 0x2c));
            status[0x32] = hands.seat_allows;
            *(short *)(status + 0x38) = unit_grenades_left_of_type(*(long *)(player + 0x2c), 0);
            *(short *)(status + 0x3a) = unit_grenades_left_of_type(*(long *)(player + 0x2c), 1);
            *(short *)(status + 0x1e) = *(short *)(unit_obj + 0x10a);
            status[0x3e] = false;
            if (*(short *)(status + 0x3c) != NONE && unit_inventory_weapon_index(*(long *)(player + 0x2c),
                (short)*(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(player + 0x2c)) + 0x212)) != NONE)
            {
                if (!weapon_can_zoom(unit_inventory_weapon_index(*(long *)(player + 0x2c),
                    (short)*(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(player + 0x2c)) + 0x212))))
                    status[0x3e] = true;
            }
            status[0x3f] = game_engine_player_has_motion_sensor(player_handle);
            status[0x40] = game_engine_player_has_shields(player_handle);
            *(real *)(status + 0x44) = unit_camouflage_get_spent_fraction(*(long *)(player + 0x2c));
            *(long *)status = new_hud_get_unit_layout((s_new_hud_unit_definition const *)g_tag_instances[*(long *)unit_obj & 0xffff].bytes,
                g_current_game_options->state == 2);
            if (*(long *)(unit_obj + 0x14) != NONE && *(short *)(unit_obj + 0x1fc) != NONE)
            {
                byte const *parent = (byte const *)OBJECT_DATUM_GET(*(long *)(unit + 0x14));
                byte const *parent_tag = g_tag_instances[*(long *)parent & 0xffff].bytes;
                byte const *seat = *(byte *const *)(parent_tag + 0x1cc) + *(short *)(unit_obj + 0x1fc) * 0xb0;
                status[0x48] = true;
                *(long *)(status + 4) = new_hud_get_seat_layout((s_new_hud_seat_table const *)g_tag_instances[*(long *)parent & 0xffff].bytes,
                    *(short *)(unit_obj + 0x1fc), g_current_game_options->state == 2);
                /* Seat bit 5 permits personal weapon displays. Bit 3 adds the mounted weapon. */
                if (!(bool)((*(dword *)seat >> 5) & 1)) hide_personal_weapons = true;
                if ((bool)((*(dword *)seat >> 3) & 1))
                {
                    long mounted_weapon = unit_inventory_weapon_index(*(long *)(unit_obj + 0x14),
                        *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(unit_obj + 0x14)) + 0x212));
                    /* A child unit can supply the weapon when the parent has none. */
                    if (mounted_weapon == NONE)
                    {
                        long child_index = *(long *)(parent + 0x10);
                        while (child_index != NONE)
                        {
                            byte const *child = (byte const *)OBJECT_DATUM_GET(child_index);
                            if ((bool)((*(dword *)(child + 4) >> 26) & 1)
                                && ((1 << child[0xaa]) & 3)
                                && (bool)((*(dword *)(g_tag_instances[*(long *)child & 0xffff].bytes + 0xbc) >> 26) & 1))
                            {
                                mounted_weapon = unit_inventory_weapon_index(child_index, *(signed char *)(child + 0x212));
                                if (mounted_weapon != NONE) break;
                            }
                            child_index = *(long *)(child + 0xc);
                        }
                    }
                    if (mounted_weapon != NONE)
                        new_hud_status_set_weapon(mounted_weapon, (long *)(status + 8), (s_hud_weapon_record *)(status + 0x50));
                }
            }
            if (!hide_personal_weapons)
            {
                if (unit_inventory_weapon_index(*(long *)(player + 0x2c),
                    *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(player + 0x2c)) + 0x212)) != NONE)
                {
                    new_hud_status_set_weapon(unit_inventory_weapon_index(*(long *)(player + 0x2c),
                        *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(player + 0x2c)) + 0x212)),
                        (long *)(status + 0xc), (s_hud_weapon_record *)(status + 0x88));
                }
                if (unit_inventory_weapon_index(*(long *)(player + 0x2c),
                    *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(player + 0x2c)) + 0x213)) != NONE)
                {
                    new_hud_status_set_weapon(unit_inventory_weapon_index(*(long *)(player + 0x2c),
                        *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(player + 0x2c)) + 0x213)),
                        (long *)(status + 0x10), (s_hud_weapon_record *)(status + 0xc0));
                }
                /* The second hand is checked twice to match the original's code. */
                if (unit_inventory_weapon_index(*(long *)(player + 0x2c),
                    *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(player + 0x2c)) + 0x213)) != NONE)
                {
                    new_hud_status_set_weapon(unit_inventory_weapon_index(*(long *)(player + 0x2c),
                        *(signed char *)((byte const *)OBJECT_DATUM_GET(*(long *)(player + 0x2c)) + 0x213)),
                        (long *)(status + 0x10), (s_hud_weapon_record *)(status + 0xc0));
                }
            }
            long unstowable_slot = unit_find_unstowable_weapon_slot(*(long *)(player + 0x2c));
            long spare_weapon = unit_find_unused_weapon(*(long *)(player + 0x2c));
            /* If one weapon cannot be stowed, the HUD picks the last weapon readied in another slot. */
            if (unstowable_slot != NONE)
            {
                long latest_ready_time = NONE;
                spare_weapon = NONE;
                for (long slot = 0; slot < 4; slot++)
                {
                    if (slot != unstowable_slot && *(long *)(unit_obj + 0x218 + slot * 4) != NONE
                        && *(long *)(unit_obj + 0x228 + slot * 4) > latest_ready_time)
                    {
                        latest_ready_time = *(long *)(unit_obj + 0x228 + slot * 4);
                        spare_weapon = *(long *)(unit_obj + 0x218 + slot * 4);
                    }
                }
            }
            if (!hide_personal_weapons && spare_weapon != NONE)
                new_hud_status_set_weapon(spare_weapon, (long *)(status + 0x14), (s_hud_weapon_record *)(status + 0xf8));
            new_hud_status_set_target_flags(*(long *)(player + 0x2c), (s_hud_target_status_view *)status);
        }
        if (game_engine_is_active())
        {
            byte const *multiplayer_globals = *(byte **)(g_tag_instances[*(long *)((byte *)g_globals_tag + 0x16c) & 0xffff].bytes + 0xc);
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
