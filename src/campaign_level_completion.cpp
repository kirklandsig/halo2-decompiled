#include "base_definitions.h"
#include "globals.h"
#include "online_tasks.h"
#include "level_catalog.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <xtl.h>
// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_game_options;
struct s_clc_source;
struct s_packed_clc;
struct s_player_settings_snapshot;
struct s_tail_transfer_options;
struct s_campaign_transition_options
{
    long field_0;
    byte field_4[4];
    double field_8;
    long initial_entropy;
    long campaign_id;
    long map_id;
    char map_path[0x104];
    byte field_120[0xd];
    bool field_12d;
    byte field_12e[0x1118 - 0x12e];
};
struct s_campaign_result_buffer
{
    byte field_0[0x340];
};
struct s_campaign_options_snapshot
{
    union
    {
        s_campaign_transition_options options;
        double field_8;
    };
};
char const g_campaign_upload_content_type[] = "application/x-halo2campaign";
void packed_clc_write(s_clc_source const *arg_0, s_packed_clc *arg_1);
bool __stdcall online_result_upload_start(s_packed_clc const *arg_0, long arg_1, char const *arg_2);
void game_options_store_players(s_player_settings_snapshot *arg_0);
void players_save_loadouts(s_tail_transfer_options *arg_0);
bool network_session_interface_set_value4d08(long arg_0, long arg_1, char const *arg_2);
void main_request_map_change(s_game_options const *arg_0);
void __stdcall main_menu_request(long arg_0);

#pragma inline_depth(0)
// Reports completion when online and requests the next campaign map or the main menu.
// @retail 0x18e960
void campaign_advance_to_next_map(void)
{
    s_campaign_result_buffer local_0;
    s_campaign_options_snapshot local_1;
    local_1.options = *(s_campaign_transition_options *)((byte *)g_current_game_options + 8);
    if (g_online_logon_task_index != NONE)
    {
        switch (online_task_get_logon_status(g_online_logon_task_index))
        {
        case 1:
            packed_clc_write((s_clc_source const *)&local_1.options, (s_packed_clc *)&local_0);
            online_result_upload_start((s_packed_clc const *)&local_0, 0x33b, g_campaign_upload_content_type);
            break;
        }
    }
    if (local_1.options.campaign_id != NONE)
    {
        long local_2 = level_next_campaign_map(local_1.options.campaign_id, local_1.options.map_id);
        if (local_2 != NONE)
        {
            s_entry_a *local_3 = level_find_campaign_scenario(local_1.options.campaign_id, local_2);
            if (local_3)
            {
                char const *local_4 = local_3->name;
                if (local_4)
                {
                    local_1.options.map_id = local_2;
                    strncpy(local_1.options.map_path, local_4, sizeof(local_1.options.map_path));
                    local_1.options.map_path[sizeof(local_1.options.map_path) - 1] = 0;
                    local_1.options.field_12d = false;
                    long local_5 = time(NULL);
                    long local_6 = rand() ^ GetTickCount();
                    local_6 ^= local_5;
                    local_1.options.initial_entropy = local_6;
                    game_options_store_players((s_player_settings_snapshot *)&local_1.options);
                    players_save_loadouts((s_tail_transfer_options *)&local_1.options);
                    if (!network_session_interface_set_value4d08(local_1.options.campaign_id, local_2, local_4))
                        main_request_map_change((s_game_options const *)&local_1.options);
                    return;
                }
            }
        }
    }
    main_menu_request(7);
}
#pragma inline_depth(255)
