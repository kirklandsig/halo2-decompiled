// @flags /O2 /Ob1 /arch:SSE /Gr
/* What follows a finished campaign level: the upload of its result and the change to the next level. */
#include "base_definitions.h"
#include "globals.h"
#include "online_tasks.h"
#include "level_catalog.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <xtl.h>

struct s_game_options;
struct s_clc_source;
struct s_packed_clc;
struct s_player_settings_snapshot;
struct s_tail_transfer_options;

/* the options of the running game, from which those of the next level are made */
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
void packed_clc_write(s_clc_source const *source, s_packed_clc *packed);
bool __stdcall online_result_upload_start(s_packed_clc const *data, long size, char const *content_type);
void game_options_store_players(s_player_settings_snapshot *snapshot);
void players_save_loadouts(s_tail_transfer_options *options);
bool network_session_interface_set_value4d08(long campaign_id, long map_id, char const *map_path);
void main_request_map_change(s_game_options const *options);
void __stdcall main_menu_request(long reason);

/* The pragma keeps the calls below as calls, as in the original. */
#pragma inline_depth(0)
// Uploads the result of the level if the player is logged on to the online service (status 1), then goes on
// to the next map of the campaign with the same players, what they carry and new random numbers. A network
// session takes the change over if there is one. Without a next map the main menu opens with reason 7.
// @retail 0x18e960
void campaign_advance_to_next_map(void)
{
    s_campaign_result_buffer result_buffer;
    s_campaign_options_snapshot snapshot;
    snapshot.options = *(s_campaign_transition_options *)((byte *)g_current_game_options + 8);
    if (g_online_logon_task_index != NONE)
    {
        switch (online_task_get_logon_status(g_online_logon_task_index))
        {
        case 1:
            packed_clc_write((s_clc_source const *)&snapshot.options, (s_packed_clc *)&result_buffer);
            online_result_upload_start((s_packed_clc const *)&result_buffer, 0x33b, g_campaign_upload_content_type);
            break;
        }
    }
    if (snapshot.options.campaign_id != NONE)
    {
        long next_map_id = level_next_campaign_map(snapshot.options.campaign_id, snapshot.options.map_id);
        if (next_map_id != NONE)
        {
            s_entry_a *next_level = level_find_campaign_scenario(snapshot.options.campaign_id, next_map_id);
            if (next_level)
            {
                char const *next_map_path = next_level->name;
                if (next_map_path)
                {
                    snapshot.options.map_id = next_map_id;
                    strncpy(snapshot.options.map_path, next_map_path, sizeof(snapshot.options.map_path));
                    snapshot.options.map_path[sizeof(snapshot.options.map_path) - 1] = 0;
                    snapshot.options.field_12d = false;
                    long current_time = time(NULL);
                    long entropy = rand() ^ GetTickCount();
                    entropy ^= current_time;
                    snapshot.options.initial_entropy = entropy;
                    game_options_store_players((s_player_settings_snapshot *)&snapshot.options);
                    players_save_loadouts((s_tail_transfer_options *)&snapshot.options);
                    if (!network_session_interface_set_value4d08(snapshot.options.campaign_id, next_map_id, next_map_path))
                        main_request_map_change((s_game_options const *)&snapshot.options);
                    return;
                }
            }
        }
    }
    main_menu_request(7);
}
#pragma inline_depth(255)
