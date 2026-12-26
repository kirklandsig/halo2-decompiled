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
#include "campaign_level_completion.h"
#include "packed_game_results.h"
#include "online_storage.h"
#include "game_options_players.h"
#include "player_interaction.h"
#include "session_local_users.h"
#include "main_map_resources.h"
#include "window_manager.h"
#include "layout_checks.h"

struct s_game_options;
struct s_clc_source;
struct s_packed_clc;
struct s_player_settings_snapshot;
struct s_tail_transfer_options;

/* The options of the running game (s_current_game from game_type on), from which those of the next level are made */
struct s_campaign_transition_options
{
	long game_type;
	byte unknown04[4];
	double random_id; /* of the game */
	long initial_random_state;
	long campaign_id;
	long map_id;
	char map_path[0x104];
	byte unknown120[0x12d - 0x120];
	bool is_single_player; /* one local player in an offline game */
	byte unknown12e[0x1118 - 0x12e];
};
CHECK_SIZE(s_campaign_transition_options, 0x1118);

/* room for the packed result of a level, which has this many bytes */
enum { k_packed_level_result_size = 0x33b };

struct s_campaign_result_buffer
{
	byte bytes[0x340];
};

/* The union gives the snapshot the alignment of a double. */
struct s_campaign_options_snapshot
{
	union
	{
		s_campaign_transition_options options;
		double alignment;
	};
};
char const g_campaign_upload_content_type[] = "application/x-halo2campaign";

/* The pragma keeps the calls below as calls, as in the original. */
#pragma inline_depth(0)
// Uploads the result if the console is online. For the next map, saves the players and their loadouts
// and sets a new random seed. Requests a local map change if session selection returns false.
// Without a next map, the main menu comes up.
// @retail 0x18e960
void campaign_advance_to_next_map(void)
{
	s_campaign_result_buffer result_buffer;
	s_campaign_options_snapshot snapshot;
	snapshot.options = *(s_campaign_transition_options *)&g_current_game->game_type;

	/* the result of this level */
	if (g_online_logon_task_index != NONE)
	{
		switch (online_task_get_logon_status(g_online_logon_task_index))
		{
		case _online_logon_connected:
			packed_clc_write((s_clc_source const *)&snapshot.options, (s_packed_clc *)&result_buffer);
			online_result_upload_start((s_packed_clc const *)&result_buffer, k_packed_level_result_size, g_campaign_upload_content_type);
			break;
		}
	}

	/* the next level */
	if (snapshot.options.campaign_id != NONE)
	{
		long next_map_id = level_next_campaign_map(snapshot.options.campaign_id, snapshot.options.map_id);
		if (next_map_id != NONE)
		{
			s_campaign_path_entry *next_level = level_find_campaign_scenario(snapshot.options.campaign_id, next_map_id);
			if (next_level)
			{
				char const *next_map_path = next_level->map_path;
				if (next_map_path)
				{
					snapshot.options.map_id = next_map_id;
					strncpy(snapshot.options.map_path, next_map_path, sizeof(snapshot.options.map_path));
					snapshot.options.map_path[sizeof(snapshot.options.map_path) - 1] = 0;
					snapshot.options.is_single_player = false;
					long current_time = time(NULL);
					long entropy = rand() ^ GetTickCount();
					entropy ^= current_time;
					snapshot.options.initial_random_state = entropy;
					game_options_store_players((s_player_settings_snapshot *)&snapshot.options);
					players_save_loadouts((s_tail_transfer_options *)&snapshot.options);
					if (!network_session_interface_set_map_selection(snapshot.options.campaign_id, next_map_id, next_map_path))
						main_request_map_change((s_game_options const *)&snapshot.options);
					return;
				}
			}
		}
	}
	main_menu_request(_menu_open_reason_campaign_completed);
}
#pragma inline_depth(255)
