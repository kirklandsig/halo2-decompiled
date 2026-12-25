// @flags /O2 /arch:SSE /Gr
// The session supplies the map, rules and roster for a new game. The local machine's role
// determines which simulation mode runs when the map loads.

#include "base_definitions.h"
#include "network_session_records.h"
#include "session_states.h"
#include "globals.h"
#include <string.h>
#include <xtl.h>
#include "game_options_defaults.h"
#include "session_options.h"
#include "main_map_transitions.h"
#include "network_session_host_and_peers.h"
#if GAME_BUILD // how many players a campaign on one screen takes
#include "campaign_players.h"
#endif

// The union gives the game defaults and the session settings the same storage.
union s_session_options_storage
{
    s_session_options options;
    byte option_bytes[0x1118];
    __int64 field_2;
};

// Matchmaking requires a playlist index. A selected difficulty means a campaign game,
// which allows up to two players on one machine. The game starts only if the map loads.
// @retail 0x6ec80
bool network_session_start_game(c_network_game_session *session, bool require_playlist)
{
    s_game_roster_machines *machines;
    short difficulty;
    byte *stored_data;
    byte *name;
    long session_kind;
    long second_id;
    s_game_roster_players *players;
    long first_id;
    long value_49c8;
    long value_4da8;
    __int64 value_4da0;
    s_session_machine machine;
    long value_18;
    bool started = false;
    bool can_start = true;
    first_id = NONE;
    second_id = NONE;
    name = 0;
    value_4da8 = NONE;
    if (session_state_is_live(session))
        value_4da8 = session->initial_random_state;
    value_4da0 = session->get_game_id();
    stored_data = 0;
    if (session_state_is_live(session))
        stored_data = session->multiplayer_rules;
    difficulty = NONE;
    if (session_state_is_live(session))
        difficulty = session->selected_difficulty;
    session_kind = NONE;
    if (session_state_is_live(session))
        session_kind = session->simulation_kind;
    value_49c8 = NONE;
    value_18 = session->network_type;
    session->get_map_selection(&first_id, &second_id, &name);
    machines = 0;
    players = 0;
    if (session_state_is_live(session) && session->has_game_roster)
    {
        machines = &session->game_machines;
        players = &session->game_players;
    }
    if (require_playlist)
    {
        value_49c8 = session->get_hopper_index();
        if (value_49c8 == NONE)
            can_start = false;
    }
    if (second_id == NONE)
        can_start = false;
    if (!name || !*name)
        can_start = false;
    if (!stored_data)
        can_start = false;
    if (machines && players)
    {
        // The placement of the mask and player index declarations matches the original's code.
        dword active_mask = 0;
        long player_index = 0;
        do
        {
            if (((s_session_player *)players)[player_index].active)
                active_mask |= 1 << player_index;
            player_index++;
        } while (player_index < 16);
        if (!machines->data[0] || !active_mask)
            can_start = false;
    }
    else
        can_start = false;
    if (session_kind >= 0 && session_kind < 3 && can_start)
    {
        long local_member_index = session->local_member_index;
        long host_member_index = session->host_member_index;
        bool is_host = local_member_index == host_member_index;
        long total_players = session->player_count;
        const s_session_member *member = &session->members[local_member_index];
        long machine_count = session->member_count;
        machine = *(const s_session_machine *)((const byte *)member + 0xa);
        if (difficulty != NONE)
        {
#if GAME_BUILD /* three or four on one screen, where the player asks for them */
            if (total_players > port_campaign_players())
#else
            if (total_players > 2)
#endif
                can_start = false;
            if (machine_count > 1)
                can_start = false;
        }
        if (can_start)
        {
            long mode;
            switch (session_kind)
            {
            case 0: mode = 1; break;
            case 1: mode = is_host ? 3 : 2; break;
            case 2: mode = is_host ? 5 : 4; break;
            default: __assume(0);
            }
            s_session_options_storage storage;
            game_options_set_defaults((s_game_options *)&storage);
            s_session_options *settings = &storage.options;
            *(long *)(storage.option_bytes + 0x14) = first_id;
            *(long *)(storage.option_bytes + 0x18) = second_id;
            strncpy(settings->name, (char *)name, sizeof(settings->name));
            settings->name[sizeof(settings->name) - 1] = 0;
            settings->simulation_mode = (char)mode;
            switch (value_18)
            {
            case 0: settings->network_type = 1; break;
            case 1: settings->network_type = 2; break;
            case 2: settings->network_type = 3; break;
            }
            *(__int64 *)(storage.option_bytes + 8) = value_4da0;
            *(long *)(storage.option_bytes + 0x10) = value_4da8;
            if (difficulty != NONE)
            {
                settings->type = 1;
                settings->selected_difficulty = difficulty;
                settings->is_cooperative = total_players > 1;
                settings->is_solo_start[0] = 0;
            }
            else
            {
                settings->type = 2;
                memcpy(settings->multiplayer_rules, stored_data, sizeof(settings->multiplayer_rules));
                *(long *)(storage.option_bytes + 0x130) = value_49c8;
            }
            memcpy(&settings->machine_mask, machines, sizeof(*machines));
            memcpy(settings->players, players, sizeof(*players));
            settings->local_machine_valid = true;
            settings->local_machine = machine;
            // Network time advances during the map change, then stays fixed for the rest of the frame.
            g_network_time_is_fixed = false;
            g_network_time_fixed_value = GetTickCount();
            if (session_options_are_valid(settings) && main_change_map(settings))
                started = true;
            g_network_time_is_fixed = true;
            g_network_time_fixed_value = GetTickCount();
        }
    }
    return started;
}

struct s_session_state_game_ids
{
    byte field_0[0x10];
    long game_id_low;
    long game_id_high;
};

// The session keeps the game ID so it can recognize this game on later updates.
// If the launch fails, the host returns to the lobby and the other machines leave.
// @retail 0x6ec10
void c_session_state::session_state_launch_game(c_network_game_session *session)
{
    if (network_session_start_game(session, false))
    {
        s_session_state_game_ids *session_state = (s_session_state_game_ids *)this;
        session_state->game_id_low = g_current_game_options->id_a;
        session_state->game_id_high = g_current_game_options->id_b;
    }
    else
    {
        long session_state = session->state;
        if (session_state == 5 || session_state == 6 || session_state == 7 || session_state == 8)
            network_session_set_mode(session, 1);
        else
        {
            // The extra copy matches the original's code.
            volatile long saved_state = session_state;
            network_session_leave(session, false);
        }
    }
}
