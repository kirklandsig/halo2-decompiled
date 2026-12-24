// @flags /O2 /Ob1 /Gr
/* Matchmaking uses the party session to choose between joining another match and hosting one.
   The party host checks eligibility and reports the matchmaking status to the other machines. */

#include "base_definitions.h"
#include "session_states.h"
#include <string.h>

struct s_session_search;
void matchmaking_setup_search(c_session_state_matchmaking *state);
void matchmaking_update_player_levels(c_session_state_matchmaking *state);
void matchmaking_check_stop_request(c_session_state_matchmaking *state);
void matchmaking_update_round_registration(c_session_state_matchmaking *state);
void session_search_update(s_session_search *search);
long network_session_check_hopper_eligibility(c_network_game_session *session, long variant_index);
long network_session_find_member(c_network_game_session *session, const s_session_member_identity *identity);
bool matchmaking_update_role_choice(c_session_state_matchmaking *state);
bool matchmaking_update_search(c_session_state_matchmaking *state);
bool matchmaking_update_joining(c_session_state_matchmaking *state);
bool matchmaking_update_party_transfer(c_session_state_matchmaking *state);
bool __stdcall matchmaking_update_joined_wait(c_session_state_matchmaking *state);
bool matchmaking_update_hosting(c_session_state_matchmaking *state);
bool __stdcall matchmaking_update_gathering(c_session_state_matchmaking *state);
bool __stdcall matchmaking_update_match_start(c_session_state_matchmaking *state);
bool network_session_host_set_value49f8(c_network_game_session *session, long status_code);

/* Losing the party returns the manager to state 0. Mode 3 runs the current matchmaking step.
   Mode 2 marks a successful search or hosting attempt. Other modes return the party to the lobby.
   A true result asks the manager to run another step immediately. */
// @retail 0x706f0
bool c_session_state_matchmaking::update()
{
	bool update_again = false;
	s_session_owner *session_owner = owner;
	c_network_game_session *party = session_owner->session_a;
	c_network_game_session *match = session_owner->session_b;
	long party_phase = party->state;
	if (!party_phase || network_session_has_begun_leaving(party))
	{
		session_owner_request_state(session_owner, 0, 0, 0);
		mode = 1;
		goto local_done;
	}
	if (party->is_session_host())
	{
		/* Mode 19 ends matchmaking if this machine becomes host after entering as a peer. */
		if (mode == 3 && !was_host_on_enter)
			mode = 19;
		/* The first byte of search_parameters records whether setup succeeded. */
		if (mode == 3 && !*(bool *)((byte *)this + 0x14))
			matchmaking_setup_search(this);
		if (mode == 3)
			matchmaking_update_player_levels(this);
		if (mode == 3 && match->state > 2 && match->state <= 8)
		{
			/* A failed map copy in the match ends the search only if that machine belongs to this party. */
			for (long member_index = 0; member_index < match->member_count; member_index++)
			{
				if (match->members[member_index].map_status == 1 &&
					network_session_find_member(party,
						(const s_session_member_identity *)&match->members[member_index]) != NONE)
					mode = 5;
			}
		}
		if (mode == 3)
		{
			long hopper_index = NONE;
			if (party->state > 2 && party->state <= 8)
				hopper_index = party->matchmaking_list_index;
			if (network_session_check_hopper_eligibility(party, hopper_index))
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
		switch (party->type)
		{
		case 6: update_again = matchmaking_update_role_choice(this); break;
		case 7: update_again = matchmaking_update_search(this); break;
		case 8: update_again = matchmaking_update_joining(this); break;
		case 9: update_again = matchmaking_update_party_transfer(this); break;
		case 13: update_again = matchmaking_update_joined_wait(this); break;
		case 10: update_again = matchmaking_update_hosting(this); break;
		case 11: update_again = matchmaking_update_gathering(this); break;
		case 12: update_again = matchmaking_update_match_start(this); break;
		default: mode = 1; break;
		}
	}
	/* The step can change the party type. The search stays open while searching, joining,
	   transferring the party or waiting after joining. */
	party_phase = party->type;
	if (party_phase != 7 && party_phase != 8 && party_phase != 9 && party_phase != 13 && is_search_active)
		session_search_stop(&is_search_active);
	if (mode != 3 && mode != 2)
	{
		if (party->is_session_host())
			network_session_set_mode(party, 1);
		session_owner_request_state(session_owner, 1, 0, 0);
		update_again = true;
	}
	if (party->is_session_host())
		network_session_host_set_value49f8(party, mode);
local_done:
	return update_again;
}
