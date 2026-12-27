// @flags /O2 /arch:SSE /Gr
/* Records the first betrayer, checks whether the victim's prompt is active and handles
   removal on the host. A teammate who assists in the kill can be recorded before the killer.
   player_lifecycle.cpp sends a client's request to the host. A successful boot removes
   the whole machine. player_betrayal_limits.cpp keeps the scores behind the prompt. */

#include "base_definitions.h"
#include "player_update_fields.h"
#include "player_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "player_betrayal_prompt.h"
#include "simulation_entity_create.h"
#include "record_pool.h"
#include "network_session_host_and_peers.h"
#include "game_engine_events.h"
#include "data_array.h"
#include "game_engine_shared_rules.h"
#include "simulation_view_records.h"

enum
{
	k_betrayal_prompt_started = 0x1000,
	k_betrayal_prompt_seconds = 10,
	k_boot_player_event = 0x26
};

// Looks up the player by slot without checking whether the slot has been reused.
static inline s_player_datum *game_engine_player_get(long player_index)
{
	return (s_player_datum *)(g_player_records->data + (player_index & k_player_slot_mask) * sizeof(s_player_datum));
}

// Records the first teammate who betrayed the victim for the prompt. Later calls leave that choice
// in place until the victim respawns. The distributed host marks the change for the next update
// to clients if it owns the victim's simulation entity.
// @retail 0x162bf0
void game_engine_record_betrayer(long player_index, long betrayer_player_index)
{
	s_player_datum *player = game_engine_player_get(player_index);

	if (player->betrayer_player_index == NONE)
	{
		player->betrayer_player_index = betrayer_player_index;
		if (game_engine_get())
		{
			long slot = g_multiplayer_match_state->slots[(short)player_index];

			if (slot != NONE)
			{
				simulation_entity_mark_changed(slot, k_player_update_betrayer_flag);
			}
		}
	}
}

// Returns true while a dead player's betrayal prompt is active and only then writes the
// betrayer's index to betrayer_player_index. The first qualifying check starts the prompt.
// Its start time stays set even after timeout until the victim respawns or the betrayer
// no longer qualifies.
// @retail 0x162c50
bool game_engine_has_betrayal_prompt(long player_index, long *betrayer_player_index)
{
	bool result = false;
	s_player_datum *player = game_engine_player_get(player_index);

	if (player->unit_index == NONE)
	{
		long betrayer_index = player->betrayer_player_index;

		if (betrayer_index != NONE)
		{
			s_player_datum *betrayer = (s_player_datum *)record_pool_lookup(g_player_records, betrayer_index);

			if (betrayer && betrayer->has_reached_betrayal_limit &&
				betrayer->user_index == NONE && !(betrayer->flags_word & k_player_has_left_flag))
			{
				long ticks = g_game_time_globals->ticks_per_second * k_betrayal_prompt_seconds;

				if (!(player->flags_word & k_betrayal_prompt_started))
				{
					player->flags_word |= k_betrayal_prompt_started;
					player->betrayal_prompt_start_time = g_game_time_globals->game_time;
				}
				if (g_game_time_globals->game_time - player->betrayal_prompt_start_time < ticks)
				{
					*betrayer_player_index = betrayer_index;
					result = true;
				}
				goto done;
			}
		}
	}
	player->flags_word &= ~k_betrayal_prompt_started;
	player->betrayal_prompt_start_time = 0;
done:
	return result;
}

// Requests that a player be booted from the session. Only the host can remove the whole machine.
// The announcement comes before the machine lookup, so it can occur even if the lookup fails.
// A host handoff, host transition or session disband can also prevent removal.
// @retail 0x162d00
void game_engine_boot_player(long player_index)
{
	s_player_datum *player = (s_player_datum *)datum_get_inlined(g_player_records, player_index);

	if (player)
	{
		s_event event;
		c_network_game_session *session;
		long member_index;

		game_engine_event_initialize_inline(&event, _match_event_group, k_boot_player_event);
		game_engine_event_set_effect_player_inline(&event, player_index);
		game_engine_event_send_inline(&event);
		session = g_simulation_session_tracker->session;
		member_index = network_session_find_member_by_machine(session, &player->machine_address);
		if (member_index != NONE)
		{
			network_session_host_boot_member(session, member_index);
		}
	}
}
