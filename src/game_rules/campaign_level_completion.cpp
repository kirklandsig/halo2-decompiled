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
#include "game_option_records.h"
#include "game_options_players.h"
#include "player_interaction.h"
#include "session_local_users.h"
#include "main_map_resources.h"
#include "window_manager.h"
#include "layout_checks.h"

enum { k_campaign_result_buffer_capacity = 0x340 };

/* Holds the packed campaign level result (clc) that packed_clc_write builds from the game options
   snapshot. The buffer has 832 bytes. Only the first k_packed_level_result_size (827) bytes
   hold the result and go to the server. */
struct s_campaign_result_buffer
{
	byte bytes[k_campaign_result_buffer_capacity];
};

/* The union gives the snapshot the alignment of a double. */
struct s_campaign_options_snapshot
{
	union
	{
		s_game_options options;
		double alignment;
	};
};
char const g_campaign_upload_content_type[] = "application/x-halo2campaign";

/* The pragma keeps the calls below as calls, as in the original. */
#pragma inline_depth(0)
// Prepares the next campaign map or requests the main menu if there is none. If connected,
// tries to queue the result for upload and continues even if that fails. A local map change request
// carries the players and their loadouts over with a new random seed.
// @retail 0x18e960
void campaign_advance_to_next_map(void)
{
	s_campaign_result_buffer result_buffer;
	s_campaign_options_snapshot snapshot;
	/* The options begin after the eight-byte header of s_current_game. */
	snapshot.options = *(s_game_options *)&g_current_game->game_mode;

	/* the result of this level */
	if (g_online_logon_task_index != NONE)
	{
		switch (online_task_get_logon_status(g_online_logon_task_index))
		{
		case _online_logon_connected:
			packed_clc_write((s_clc_source const *)&snapshot.options, (s_packed_clc *)&result_buffer);
			online_result_upload_start(result_buffer.bytes, k_packed_level_result_size,
				g_campaign_upload_content_type);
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
					snapshot.options.is_solo_start = false;
					long current_time = time(NULL);
					long entropy = rand() ^ GetTickCount();
					entropy ^= current_time;
					snapshot.options.initial_random_state = entropy;
					game_options_store_players(&snapshot.options);
					players_save_loadouts(&snapshot.options);

					/* A live party returns true even for nonleaders. Only the leader sets the map or asks
					   the host to set it. Without a live party, request the map change locally. */
					if (!network_session_interface_set_map_selection(snapshot.options.campaign_id,
						next_map_id, next_map_path))
						main_request_map_change(&snapshot.options);
					return;
				}
			}
		}
	}
	main_menu_request(_menu_open_reason_campaign_completed);
}
#pragma inline_depth(255)
