// @flags /O2 /Ob1 /Gr
#include "base_definitions.h"
#include "session_states.h"
#include "network_configuration_records.h"
#include <xtl.h>
#include <string.h>

void network_session_close(c_network_game_session *arg_0);
bool matchmaking_enter_started_match(c_session_state_matchmaking *arg_0);
bool network_session_is_leaving(c_network_game_session *arg_0);
bool network_session_players_match(c_network_game_session *arg_0, c_network_game_session *arg_1);
long network_clock_elapsed(long arg_0);
struct s_session_search;
struct s_search_session;
void session_search_mark_session(s_session_search *arg_0, const s_search_session *arg_1);
bool __stdcall network_session_join(c_network_game_session *arg_0, long arg_1, long arg_2,
	const XNKID *arg_3, const XNKEY *arg_4, const s_session_member_identity *arg_5,
	long arg_6, const dword *arg_7, const long *arg_8, const long *arg_9,
	bool arg_10, long arg_11, const s_session_id *arg_12, const void *arg_13);

struct s_session_user_identity
{
	dword user_id_and_flags[3];
};

PRIVATE inline bool network_session_has_join_target(c_network_game_session *arg_0)
{
	bool local_0 = false;
	if (arg_0->state > 2 && arg_0->state <= 8 && arg_0->has_join_destination)
	{
		local_0 = true;
	}
	return local_0;
}

// Joins the local players to the match session named by the party, leaving any other match session.
// @retail 0x71e00
void matchmaking_follow_leader(c_session_state *arg_0)
{
	c_network_game_session *local_0 = arg_0->owner->session_a;
	c_network_game_session *local_1 = arg_0->owner->session_b;
	s_session_snapshot local_2;
	if (session_state_is_live(local_0) && network_session_has_join_target(local_0))
	{
		long local_11 = local_1->state;
		memcpy(&local_2, local_0->join_destination, sizeof(local_0->join_destination));
		if (local_11)
		{
			const s_session_id *local_3 = NULL;
			if (local_1->has_session_key)
				local_3 = (const s_session_id *)&local_1->session_id_low;
			if (memcmp(local_3, local_2.session_id, sizeof(s_session_id)) != 0)
				network_session_close(local_1);
			if (local_1->state)
				goto local_12;
		}
		{
			long local_4 = 0;
			s_session_user_identity local_5[4];
			long local_6[4];
			long local_7[4];
			long local_8 = 0;
			do
			{
				if (local_0->player_mask & (1 << local_8))
				{
					long local_13 = *(const volatile long *)&local_0->current_member;
					if (local_0->players[local_8].member_index == local_13)
					{
						local_5[local_4] = *(const s_session_user_identity *)&local_0->players[local_8].user_id;
						local_7[local_4] = NONE;
						local_6[local_4] = NONE;
						local_4++;
					}
				}
				local_8++;
			} while (local_8 < 16);
			if (local_4 > 0)
			{
				const s_session_id *local_9 = NULL;
				if (local_0->state && local_0->has_session_key)
					local_9 = (const s_session_id *)&local_0->session_id_low;
				s_session_id local_10 = *local_9;
				network_session_join(local_1, 2, local_2.uses_lan_transport,
					(const XNKID *)local_2.session_id, (const XNKEY *)local_2.session_key,
					(const s_session_member_identity *)local_2.words, local_4,
					local_5[0].user_id_and_flags, local_7, local_6, false, 0, &local_10, NULL);
			}
		}
	local_12:;
	}
}

#pragma inline_depth(0)
// Has the host of the match session start the match, while the others follow into the session.
// @retail 0x71d70
bool __stdcall matchmaking_update_match_start(c_session_state_matchmaking *arg_0)
{
	c_session_state_matchmaking *const *local_6 = &arg_0;
	s_session_owner *local_0 = (*local_6)->owner;
	c_network_game_session *local_1 = local_0->session_a;
	c_network_game_session *local_2 = local_0->session_b;
	bool local_3 = matchmaking_enter_started_match(arg_0);
	if (!local_3 && !local_0->failed)
	{
		long local_4 = local_1->state;
		if (local_4 == 5 || local_4 == 6 || local_4 == 7 || local_4 == 8)
		{
			if (local_2->is_session_host())
				network_session_set_mode(local_2, 2);
			else
				arg_0->mode = 14;
			local_3 = true;
		}
		else
		{
			volatile long local_5 = local_4;
			matchmaking_follow_leader(arg_0);
		}
	}
	return local_3;
}
#pragma inline_depth(255)

// Waits until the party is in the match session, and searches again if that takes too long.
// @retail 0x712d0
bool matchmaking_update_party_transfer(c_session_state_matchmaking *arg_0)
{
	bool local_0 = false;
	s_session_owner *local_1 = arg_0->owner;
	c_network_game_session *local_2 = local_1->session_a;
	c_network_game_session *local_3 = local_1->session_b;
	if (local_2->type == 9)
	{
		if (local_2->is_session_host())
		{
			if (!local_3->state)
			{
				if (arg_0->is_search_active)
					session_search_mark_session((s_session_search *)&arg_0->is_search_active,
						(const s_search_session *)((byte *)arg_0 + 0xa20));
				network_session_set_mode(local_2, 7);
				local_0 = true;
			}
			else if (network_session_players_match(local_2, local_3))
			{
				network_session_set_mode(local_2, 13);
				local_0 = true;
			}
			else if (network_clock_elapsed(arg_0->transfer_start_time) > g_network_configuration.match_transfer_time)
			{
				if (arg_0->is_search_active)
					session_search_mark_session((s_session_search *)&arg_0->is_search_active,
						(const s_search_session *)((byte *)arg_0 + 0xa20));
				network_session_set_mode(local_2, 7);
				local_0 = true;
			}
		}
		else
			matchmaking_follow_leader(arg_0);
	}
	return local_0;
}

// Waits in the match session of another host, and searches again when that session is lost.
// @retail 0x71390
bool __stdcall matchmaking_update_joined_wait(c_session_state_matchmaking *arg_0)
{
	s_session_owner *local_0 = arg_0->owner;
	c_network_game_session *local_1 = local_0->session_a;
	c_network_game_session *local_2 = local_0->session_b;
	bool local_3 = false;
	if (local_1->type == 13)
	{
		local_3 = matchmaking_enter_started_match(arg_0);
		if (!local_3 && !local_0->failed)
		{
			if (!local_2->state)
			{
				local_2 = local_1;
				if (local_2->is_session_host())
				{
					if (arg_0->is_search_active)
						session_search_mark_session((s_session_search *)&arg_0->is_search_active,
							(const s_search_session *)((byte *)arg_0 + 0xa20));
					network_session_set_mode(local_2, 7);
					local_3 = true;
				}
				else
					matchmaking_follow_leader(arg_0);
			}
			else
			{
				if (local_2->is_session_host() && local_2->type != 14 &&
					!network_session_is_leaving(local_2))
				{
					network_session_set_mode(local_2, 14);
					local_3 = true;
				}
				if (local_1->is_session_host() && local_2->type == 14)
				{
					network_session_set_mode(local_1, 7);
					local_3 = true;
				}
			}
		}
	}
	return local_3;
}
