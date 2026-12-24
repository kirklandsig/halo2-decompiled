// @flags /O2 /Ob1 /Gr
// The party stays together in session_a while its players join the match in session_b.
// The party host tracks the transfer and resumes the search if the match falls through.

#include "base_definitions.h"
#include "session_states.h"
#include "network_configuration_records.h"
#include <xtl.h>
#include <string.h>

void network_session_close(c_network_game_session *session);
bool matchmaking_enter_started_match(c_session_state_matchmaking *context);
bool network_session_is_leaving(c_network_game_session *session);
bool network_session_players_match(c_network_game_session *session, c_network_game_session *other);
long network_clock_elapsed(long start_time);
struct s_session_search;
struct s_search_session;
void session_search_mark_session(s_session_search *search, const s_search_session *session);
bool __stdcall network_session_join(c_network_game_session *session, long network_mode, long use_lan,
	const XNKID *session_id, const XNKEY *session_key, const s_session_member_identity *host,
	long player_count, const dword *identities, const long *levels, const long *ratings,
	bool reserve, long timeout, const s_session_id *party_id, const void *details);

struct s_session_user_identity
{
	dword user_id_and_flags[3];
};

PRIVATE inline bool network_session_has_join_target(c_network_game_session *session)
{
	bool has_target = false;
	if (session->state > 2 && session->state <= 8 && session->has_join_destination)
	{
		has_target = true;
	}
	return has_target;
}

// Each machine leaves any other match and joins the leader's destination with its own players.
// The leader arranges places for the whole party, so followers leave their levels and ratings at NONE.
// @retail 0x71e00
void matchmaking_follow_leader(c_session_state *context)
{
	c_network_game_session *party = context->owner->session_a;
	c_network_game_session *match = context->owner->session_b;
	s_session_snapshot destination;
	if (session_state_is_live(party) && network_session_has_join_target(party))
	{
		long match_state = match->state;
		memcpy(&destination, party->join_destination, sizeof(party->join_destination));
		if (match_state)
		{
			const s_session_id *match_id = NULL;
			if (match->has_session_key)
				match_id = (const s_session_id *)&match->session_id_low;
			if (memcmp(match_id, destination.session_id, sizeof(s_session_id)) != 0)
				network_session_close(match);
			if (match->state)
				goto skip_join;
		}
		{
			long local_count = 0;
			s_session_user_identity identities[4];
			long ratings[4];
			long levels[4];
			long player_index = 0;
			do
			{
				if (party->player_mask & (1 << player_index))
				{
					long local_member = *(const volatile long *)&party->current_member;
					if (party->players[player_index].member_index == local_member)
					{
						identities[local_count] = *(const s_session_user_identity *)&party->players[player_index].user_id;
						levels[local_count] = NONE;
						ratings[local_count] = NONE;
						local_count++;
					}
				}
				player_index++;
			} while (player_index < 16);
			if (local_count > 0)
			{
				const s_session_id *party_id = NULL;
				if (party->state && party->has_session_key)
					party_id = (const s_session_id *)&party->session_id_low;
				s_session_id party_id_copy = *party_id;
				network_session_join(match, 2, destination.uses_lan_transport,
					(const XNKID *)destination.session_id, (const XNKEY *)destination.session_key,
					(const s_session_member_identity *)destination.words, local_count,
					identities[0].user_id_and_flags, levels, ratings, false, 0, &party_id_copy, NULL);
			}
		}
	skip_join:;
	}
}

// The inline depth and the unused state copy match the original's code.
#pragma inline_depth(0)
// The party host must also host the match to start it. Otherwise it ends matchmaking with mode 14.
// Other party members keep following the leader until the match starts.
// @retail 0x71d70
bool __stdcall matchmaking_update_match_start(c_session_state_matchmaking *context)
{
	c_session_state_matchmaking *const *state_ref = &context;
	s_session_owner *session_owner = (*state_ref)->owner;
	c_network_game_session *party = session_owner->session_a;
	c_network_game_session *match = session_owner->session_b;
	bool advanced = matchmaking_enter_started_match(context);
	if (!advanced && !session_owner->failed)
	{
		long party_state = party->state;
		if (party_state == 5 || party_state == 6 || party_state == 7 || party_state == 8)
		{
			if (match->is_session_host())
				network_session_set_mode(match, 2);
			else
				context->mode = 14;
			advanced = true;
		}
		else
		{
			volatile long unused_state = party_state;
			matchmaking_follow_leader(context);
		}
	}
	return advanced;
}
#pragma inline_depth(255)

// The host waits for every party player to appear in the match roster. If the match disappears or
// the transfer times out, the host marks it as seen in any active search and resumes searching.
// @retail 0x712d0
bool matchmaking_update_party_transfer(c_session_state_matchmaking *context)
{
	bool advanced = false;
	s_session_owner *session_owner = context->owner;
	c_network_game_session *party = session_owner->session_a;
	c_network_game_session *match = session_owner->session_b;
	if (party->type == 9)
	{
		if (party->is_session_host())
		{
			if (!match->state)
			{
				if (context->is_search_active)
					session_search_mark_session((s_session_search *)&context->is_search_active,
						(const s_search_session *)((byte *)context + 0xa20));
				network_session_set_mode(party, 7);
				advanced = true;
			}
			else if (network_session_players_match(party, match))
			{
				network_session_set_mode(party, 13);
				advanced = true;
			}
			else if (network_clock_elapsed(context->transfer_start_time) > g_network_configuration.match_transfer_time)
			{
				if (context->is_search_active)
					session_search_mark_session((s_session_search *)&context->is_search_active,
						(const s_search_session *)((byte *)context + 0xa20));
				network_session_set_mode(party, 7);
				advanced = true;
			}
		}
		else
			matchmaking_follow_leader(context);
	}
	return advanced;
}

// The party waits for another host to start the match. If this machine takes over the match, it puts
// the session in departure mode (14). The party host resumes the search on departure or loss of the match.
// @retail 0x71390
bool __stdcall matchmaking_update_joined_wait(c_session_state_matchmaking *context)
{
	s_session_owner *session_owner = context->owner;
	c_network_game_session *party = session_owner->session_a;
	c_network_game_session *session = session_owner->session_b;
	bool advanced = false;
	if (party->type == 13)
	{
		advanced = matchmaking_enter_started_match(context);
		if (!advanced && !session_owner->failed)
		{
			if (!session->state)
			{
				session = party;
				if (session->is_session_host())
				{
					if (context->is_search_active)
						session_search_mark_session((s_session_search *)&context->is_search_active,
							(const s_search_session *)((byte *)context + 0xa20));
					network_session_set_mode(session, 7);
					advanced = true;
				}
				else
					matchmaking_follow_leader(context);
			}
			else
			{
				if (session->is_session_host() && session->type != 14 &&
					!network_session_is_leaving(session))
				{
					network_session_set_mode(session, 14);
					advanced = true;
				}
				if (party->is_session_host() && session->type == 14)
				{
					network_session_set_mode(party, 7);
					advanced = true;
				}
			}
		}
	}
	return advanced;
}
