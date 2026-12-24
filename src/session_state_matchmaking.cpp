// @flags /O2 /Ob1 /Gr
#include "base_definitions.h"
#include "session_states.h"
#include <string.h>

struct s_session_search;
void matchmaking_setup_search(c_session_state_matchmaking *arg_0);
void matchmaking_update_player_levels(c_session_state_matchmaking *arg_0);
void matchmaking_check_stop_request(c_session_state_matchmaking *arg_0);
void matchmaking_update_round_registration(c_session_state_matchmaking *arg_0);
void session_search_update(s_session_search *arg_0);
long network_session_check_hopper_eligibility(c_network_game_session *arg_0, long arg_1);
long network_session_find_member(c_network_game_session *arg_0, const s_session_member_identity *arg_1);
bool matchmaking_update_role_choice(c_session_state_matchmaking *arg_0);
bool matchmaking_update_search(c_session_state_matchmaking *arg_0);
bool matchmaking_update_joining(c_session_state_matchmaking *arg_0);
bool matchmaking_update_party_transfer(c_session_state_matchmaking *arg_0);
bool __stdcall matchmaking_update_joined_wait(c_session_state_matchmaking *arg_0);
bool matchmaking_update_hosting(c_session_state_matchmaking *arg_0);
bool __stdcall matchmaking_update_gathering(c_session_state_matchmaking *arg_0);
bool __stdcall matchmaking_update_match_start(c_session_state_matchmaking *arg_0);
bool network_session_host_set_value49f8(c_network_game_session *arg_0, long arg_1);

/* one matchmaking update: resets when the session is gone, runs the setup
   steps while the mode stays 3, dispatches by session type, and leaves the
   state when the mode changes */
// @retail 0x706f0
bool c_session_state_matchmaking::update()
{
	bool local_3 = false;
	s_session_owner *local_0 = owner;
	c_network_game_session *local_1 = local_0->session_a;
	c_network_game_session *local_2 = local_0->session_b;
	long local_4 = local_1->state;
	if (!local_4 || network_session_has_begun_leaving(local_1))
	{
		session_owner_request_state(local_0, 0, 0, 0);
		mode = 1;
		goto local_done;
	}
	if (local_1->is_session_host())
	{
		if (mode == 3 && !was_host_on_enter)
			mode = 19;
		if (mode == 3 && !*(bool *)((byte *)this + 0x14))
			matchmaking_setup_search(this);
		if (mode == 3)
			matchmaking_update_player_levels(this);
		if (mode == 3 && local_2->state > 2 && local_2->state <= 8)
		{
			for (long local_5 = 0; local_5 < local_2->member_count; local_5++)
			{
				if (local_2->members[local_5].map_status == 1 &&
					network_session_find_member(local_1,
						(const s_session_member_identity *)&local_2->members[local_5]) != NONE)
					mode = 5;
			}
		}
		if (mode == 3)
		{
			long local_6 = NONE;
			if (local_1->state > 2 && local_1->state <= 8)
				local_6 = local_1->matchmaking_list_index;
			if (network_session_check_hopper_eligibility(local_1, local_6))
				mode = 7;
		}
		if (mode == 3)
			matchmaking_check_stop_request(this);
	}
	if (is_search_active)
		session_search_update((s_session_search *)&is_search_active);
	matchmaking_update_round_registration(this);
	if (mode == 3)
	{
		switch (local_1->type)
		{
		case 6: local_3 = matchmaking_update_role_choice(this); break;
		case 7: local_3 = matchmaking_update_search(this); break;
		case 8: local_3 = matchmaking_update_joining(this); break;
		case 9: local_3 = matchmaking_update_party_transfer(this); break;
		case 13: local_3 = matchmaking_update_joined_wait(this); break;
		case 10: local_3 = matchmaking_update_hosting(this); break;
		case 11: local_3 = matchmaking_update_gathering(this); break;
		case 12: local_3 = matchmaking_update_match_start(this); break;
		default: mode = 1; break;
		}
	}
	local_4 = local_1->type;
	if (local_4 != 7 && local_4 != 8 && local_4 != 9 && local_4 != 13 && is_search_active)
		session_search_stop(&is_search_active);
	if (mode != 3 && mode != 2)
	{
		if (local_1->is_session_host())
			network_session_set_mode(local_1, 1);
		session_owner_request_state(local_0, 1, 0, 0);
		local_3 = true;
	}
	if (local_1->is_session_host())
		network_session_host_set_value49f8(local_1, mode);
local_done:
	return local_3;
}
