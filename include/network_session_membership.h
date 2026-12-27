/* The host assigns players to machines, reserves open places and sends changes to the roster.
   During a host election the peers compare which machines each candidate can reach.
   For matchmaking, the host lists parties and their players' levels and ratings in a separate summary.
   The summary can include players still joining the session. */

#ifndef NETWORK_SESSION_MEMBERSHIP_H
#define NETWORK_SESSION_MEMBERSHIP_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"

class c_network_game_session;
struct s_session_peer_map;
struct s_session_member_identity;
struct s_session_summary;
struct s_session_id;

/* Adds a player to the session roster and to the player's machine. The caller supplies both the session-wide
   player index and the slot on that machine. Only the host marks a matching reservation as filled. */
void __fastcall network_session_add_player(
	c_network_game_session *session, long member_index, const XUID *xuid, long player_index, long slot);

/* Free the player slot. On the host a matching active reservation holds the place again. */
void __fastcall network_session_remove_player(c_network_game_session *session, long player_index);

/* Remove the player and advance both the roster version and its change count. */
void __fastcall network_session_remove_player_and_update(c_network_game_session *session, long player_index);

/* Expire active reservations older than their timeout in milliseconds. NONE keeps a place indefinitely. */
void __fastcall network_session_expire_reservations(c_network_game_session *session);

/* Returns the number of places open to players without reservations.
   Joined players already count against the limit, so only unfilled reservations cost extra slots. */
long __fastcall network_session_get_open_slot_count(c_network_game_session *session);

/* Prepares the session for a new host. Keeps the roster but discards reservations and pending acknowledgements.
   Clearing the saved versions forces full updates. With reset_limits, restores the machine and player limits
   to 16 and advances the settings version. */
void __fastcall network_session_reset_membership(c_network_game_session *session, bool reset_limits);

/* Compare two s_network_session_membership blocks and write an s_membership_update. Matching machines
   by identity preserves their players when indices change. A null previous_data gives a full roster
   including the leader. */
void __stdcall network_session_build_membership_update(
	c_network_game_session *session, const byte *current_data, const byte *previous_data, byte *update_data);

/* Marks the session as disconnected and keeps the reason, an e_network_session_disconnect_reason, for the
   session manager. */
void __fastcall network_session_disconnect(c_network_game_session *session, long reason);

/* Remove this member from the host candidates. If it was the selected successor, cancel the proposal
   and restart the search timer. */
void __fastcall network_session_remove_host_candidate(c_network_game_session *session, long member_index);

/* Forgets the host's refusals of local players and lets the next clock request go out at once. */
void __fastcall network_session_reset_refusals_and_clock(c_network_game_session *session);

/* Makes this machine the host. A peer that enters hosting directly starts with fresh limits
   and waits for every member with a channel to confirm the current mode.
   A host finishing a transition skips both steps here. */
void __fastcall network_session_enter_state_hosting(c_network_game_session *session);

/* Starts an election by proposing this machine as host. The pending mask starts with this machine
   and gains peers as their valid proposals arrive. The failed mask starts with the former host alone.
   These masks use session member indices. The proposal's masks use its own machine order. */
void __fastcall network_session_enter_state_election(c_network_game_session *session);

/* Propose this machine as host, put it in slot zero of the map and return its session member index.
   The previous_host identity and membership version identify the election. */
long __fastcall network_session_build_peer_map(c_network_game_session *session, s_session_peer_map *map);

/* Return the last map slot with this machine address, or NONE. */
long __fastcall session_peer_map_find_machine(s_session_peer_map *map, const s_session_member_identity *member);

/* Return true if the exchange adds a machine to the set the proposed host can reach.
   One of the two machines must be the proposed host for the exchange to change the map. */
bool __fastcall session_peer_map_update_reachable(
	s_session_member_identity *first, s_session_peer_map *map, s_session_member_identity *second);

/* Records whether a machine agrees on the proposed host and returns true when its vote changes.
   After a peer drops out, the remaining machines must agree on a host for a time before it takes over.
   A changed vote restarts that wait. A new vote in favor counts as a change even when the machine
   list is full and cannot record it. */
bool __fastcall session_peer_map_set_agreement(
	s_session_peer_map *map, const s_session_member_identity *member, bool agrees);

/* These two lookups return the summary index or NONE. user_address points to an XUID. */
long __stdcall session_summary_find_player(s_session_summary *summary, long user_address);
long __stdcall session_summary_find_party(s_session_summary *summary, const s_session_id *id);

/* Returns true if any of these players is already in the summary. */
bool __fastcall session_summary_has_any_player(s_session_summary *summary, const XUID *users, long user_count);

/* Return the index of the first party in the summary with this clan ID, or NONE. */
long __fastcall session_summary_find_party_by_clan(s_session_summary *summary, const XUID *group_id);

/* Return the highest playlist level in this party, or NONE if no player has one. */
long __fastcall session_summary_get_party_highest_level(s_session_summary *summary, long party_index);

/* Returns the level at which a player is matched, or NONE if the level is unknown.
   A hopper is a matchmaking playlist. For every playlist except the first, the player's level can
   rise to the lowest level that can match the highest level in the same party. */
long __fastcall session_summary_get_adjusted_level(
	s_session_summary *summary, long player_index, long hopper_index);

/* Returns true if the counts, party indices, levels and ratings are in range. Each player must belong to a
   listed party. Levels fit in 7 bits and ratings in 30 bits. Either value can also be NONE, which the encoder
   represents with a clear presence bit. */
bool __fastcall session_summary_valid(const s_session_summary *summary);

/* Return true if the summary adds the party and all its players. Record the network time
   when the host adds the party to the summary.
   Return false and leave the summary unchanged if it lacks room or already lists the party or
   any of these players. */
bool __fastcall session_summary_add_party(
	s_session_summary *summary, s_session_id *id, const XUID *group_id, long player_count,
	XUID *players, const long *hopper_ratings, const long *hopper_levels);

#endif
