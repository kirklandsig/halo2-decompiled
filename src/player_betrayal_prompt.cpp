// @flags /O2 /arch:SSE /Gr
/* A player killed by a teammate (betrayed) can get a prompt to remove, or boot, the betrayer from the game.
   game_engine_record_betrayer keeps the first betrayer for the victim's prompt. An assisting teammate can
   be recorded before the killer. game_engine_has_betrayal_prompt checks whether the prompt is active and
   runs its timer. game_engine_boot_player removes the betrayer's whole machine if it runs on the host.
   A distributed client leaves the rules of a network game to the host, so player_lifecycle.cpp sends its
   boot request there and calls game_engine_boot_player directly in every other mode.
   player_betrayal_limits.cpp tracks the scores behind the prompt. */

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
	k_betrayal_prompt_started = 0x1000, /* a flag of the victim's flags_word, still set when the time is up */
	k_betrayal_prompt_seconds = 10,
	k_boot_player_event = 0x26 /* announces a boot, in _game_event_group_general */
};

// Returns the player's record by slot without checking whether the slot has been reused.
static inline s_player_datum *game_engine_player_get(long player_index)
{
	return (s_player_datum *)(g_player_records->data + (player_index & k_player_slot_mask) * sizeof(s_player_datum));
}

// Records the betrayer for the victim's prompt unless one is already recorded.
// The first tick of the victim's next life clears the record (game_engine_update_player_timers), except on
// distributed clients, whose record follows the host's updates.
// In multiplayer the host sends the betrayer's slot to those clients through the victim's simulation entity, the
// record that carries changes to the player. Marking the field has the host compare the slot and send it only
// if it changed.
// @retail 0x162bf0
void game_engine_record_betrayer(long victim_player_index, long betrayer_player_index)
{
	s_player_datum *victim = game_engine_player_get(victim_player_index);

	if (victim->betrayer_player_index == NONE)
	{
		victim->betrayer_player_index = betrayer_player_index;
		if (game_engine_get())
		{
			// The low word of a player index is the player's slot.
			long victim_entity_identifier = g_multiplayer_match_state->player_entity_indices[(short)victim_player_index];

			if (victim_entity_identifier != NONE)
			{
				simulation_entity_mark_changed(victim_entity_identifier, k_player_update_betrayer_flag);
			}
		}
	}
}

// Returns true while the victim's prompt is active and only then writes the betrayer's index.
// The victim must have no unit. The betrayer's record must be valid, with no local user, still in the game
// and flagged for reaching the betrayal limit.
// The first check that finds all this starts the ten-second timer. An expired timer stays set and keeps the
// prompt off. A check that finds a condition unmet clears the timer, and the prompt can then start again.
// @retail 0x162c50
bool game_engine_has_betrayal_prompt(long victim_player_index, long *betrayer_player_index)
{
	bool result = false;
	s_player_datum *victim = game_engine_player_get(victim_player_index);

	if (victim->unit_index == NONE)
	{
		long betrayer_index = victim->betrayer_player_index;

		if (betrayer_index != NONE)
		{
			s_player_datum *betrayer = (s_player_datum *)record_pool_lookup(g_player_records, betrayer_index);

			if (betrayer && betrayer->has_reached_betrayal_limit &&
				betrayer->user_index == NONE && !(betrayer->flags_word & k_player_has_left_flag))
			{
				long ticks = g_game_time_globals->ticks_per_second * k_betrayal_prompt_seconds;

				if (!(victim->flags_word & k_betrayal_prompt_started))
				{
					victim->flags_word |= k_betrayal_prompt_started;
					victim->betrayal_prompt_start_time = g_game_time_globals->game_time;
				}
				if (g_game_time_globals->game_time - victim->betrayal_prompt_start_time < ticks)
				{
					*betrayer_player_index = betrayer_index;
					result = true;
				}
				goto done;
			}
		}
	}
	victim->flags_word &= ~k_betrayal_prompt_started;
	victim->betrayal_prompt_start_time = 0;
done:
	return result;
}

// Announces the boot and removes the player's machine from the session if this machine is the host.
// Does nothing for an invalid player index. The announcement comes first, so it can occur without a removal.
// Distributed clients make none, since they get theirs from the host.
// A host that boots itself disconnects. Another machine stays if the session is disbanding or changing hosts.
// @retail 0x162d00
void game_engine_boot_player(long player_index)
{
	s_player_datum *player = (s_player_datum *)datum_get_inlined(g_player_records, player_index);

	if (player)
	{
		s_event event;
		c_network_game_session *session;
		long member_index;

		game_engine_event_initialize_inline(&event, _game_event_group_general, k_boot_player_event);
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
