/* s_session_summary lists the parties and players expected in a match.
   A party lists its players before searching for a match. The host publishes a roster that includes
   parties still on their way into the game. */

#ifndef NETWORK_SESSION_SUMMARY_H
#define NETWORK_SESSION_SUMMARY_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"
#include <xtl.h>
#include <xonline.h>

/* The host keeps two lists without gaps in c_network_game_session::roster_summary, one of parties and one of
   players. party_indices gives the party of each player. A party can have
   players on several consoles. Its session ID groups them together. s_matchmaking_setup
   exposes the player arrays separately so the host can pass them directly when creating a match. */
struct s_session_summary
{
	long party_count;
	s_session_id party_session_ids[MAXIMUM_PLAYERS_PER_SESSION];
	XUID party_clan_ids[MAXIMUM_PLAYERS_PER_SESSION];  /* shared clan ID or zero */
	long party_join_times[MAXIMUM_PLAYERS_PER_SESSION];  /* zero for the initial party, network time in ms when the host adds each other party to the roster */

	long player_count;
	XUID player_users[MAXIMUM_PLAYERS_PER_SESSION];
	long hopper_levels[MAXIMUM_PLAYERS_PER_SESSION];  /* playlist level or NONE */
	long hopper_ratings[MAXIMUM_PLAYERS_PER_SESSION];  /* playlist rating or NONE */
	long party_indices[MAXIMUM_PLAYERS_PER_SESSION];  /* one party index per player */

	/* Remove the party and its players and return true if the ID is found.
	   Compact both lists and clear the clan IDs even for parties that remain.
	   An unknown ID returns false and leaves the summary unchanged. */
	bool remove_party(s_session_id *id);
};
CHECK_SIZE(s_session_summary, 0x308);
CHECK_OFFSET(s_session_summary, player_count, 0x184);
CHECK_OFFSET(s_session_summary, hopper_levels, 0x248);
CHECK_OFFSET(s_session_summary, hopper_ratings, 0x288);
CHECK_OFFSET(s_session_summary, party_indices, 0x2c8);

#endif
