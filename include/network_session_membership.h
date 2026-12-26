/* The host assigns players to machines, reserves open places and sends changes to the roster.
   During a host election the peers compare which machines each candidate can reach. */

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

/* The caller supplies both the session-wide player index and the slot on the player's machine. Only the
   host marks a matching reservation as filled. */
void __fastcall network_session_add_player(
	c_network_game_session *session, long member_index, const XUID *xuid, long player_index, long slot);

/* Free the player slot. On the host a matching active reservation holds the place again. */
void __fastcall network_session_remove_player(c_network_game_session *session, long player_index);

/* Remove the player and advance both the roster version and its change count. */
void __fastcall network_session_remove_player_and_update(c_network_game_session *session, long player_index);

/* Expire active reservations older than their timeout in milliseconds. NONE keeps a place indefinitely. */
void __fastcall network_session_expire_reservations(c_network_game_session *session);

/* Joined players already count against the limit, so only unfilled reservations cost extra slots. */
long __fastcall network_session_get_open_slot_count(c_network_game_session *session);

/* A change of host keeps the roster but discards reservations and pending acknowledgements. Clearing the
   saved versions forces full updates. With reset_limits, restore the machine and player limits to 16
   and advance the settings version. */
void __fastcall network_session_reset_membership(c_network_game_session *session, bool reset_limits);

/* Compare two s_network_session_membership blocks and write an s_membership_update. Matching machines
   by identity preserves their players when indices change. A null previous_data gives a full roster
   including the leader. */
void __stdcall network_session_build_membership_update(
	c_network_game_session *session, const byte *current_data, const byte *previous_data, byte *update_data);

/* The session keeps the reason, an e_network_session_disconnect_reason, for the session manager. */
void __fastcall network_session_disconnect(c_network_game_session *session, long reason);

/* Remove this member from the host candidates. If it was the selected successor, cancel the proposal
   and restart the search timer. */
void __fastcall network_session_clear_peer(c_network_game_session *session, long peer_index);

/* A change of connection clears local player refusals and lets the next clock request go out at once. */
void __fastcall network_session_reset_refusals_and_clock(c_network_game_session *session);

/* A peer taking over as host starts with fresh limits and waits for every
   member with a channel to confirm the current mode. */
void __fastcall network_session_enter_state_hosting(c_network_game_session *session);

/* Propose this machine as host. Initially only this machine is pending and only the former host has
   failed. These masks use session member indices. The proposal's masks use its own machine order. */
void __fastcall network_session_enter_state_election(c_network_game_session *session);

/* Propose this machine as host, put it in slot zero of the map and return its session member index.
   The previous_host identity and membership version identify the election. */
long __fastcall network_session_build_peer_map(c_network_game_session *session, s_session_peer_map *map);

/* Return the last map slot with this machine address, or NONE. */
long __fastcall session_peer_map_find_machine(s_session_peer_map *map, const s_session_member_identity *member);

/* An exchange between two peers adds evidence of reachability only if one is the proposed host. The result
   is true when the other peer gains a bit in the map. */
bool __fastcall session_peer_map_update_reachable(
	s_session_member_identity *first, s_session_peer_map *map, s_session_member_identity *second);

/* Peers use changes in agreement on the proposed host to restart the election's stability timer. Adding a
   new connection reports success even when the machine list is full and cannot record it. */
bool __fastcall session_peer_map_set_connected(
	s_session_peer_map *map, const s_session_member_identity *member, bool connected);

/* In the summary functions below, one machine entry represents a whole party, identified by its session ID.
   These two lookups return the summary index or NONE. user_address points to an XUID. */
long __stdcall session_summary_find_player(s_session_summary *summary, long user_address);
long __stdcall session_summary_find_machine(s_session_summary *summary, const s_session_id *id);

bool __fastcall session_summary_has_any_player(s_session_summary *summary, const XUID *users, long user_count);

/* Return the first machine with this clan ID, or NONE. */
long __fastcall session_summary_find_machine_group(s_session_summary *summary, const XUID *group_id);

/* Return the highest playlist level on this machine, or NONE if no player has one. */
long __fastcall session_summary_get_machine_highest_value(s_session_summary *summary, long machine_index);

/* For any playlist but the first, a player's level can rise to the lowest level that can match the highest
   level on the same machine. An unknown level stays unknown. */
long __fastcall session_summary_get_player_value(
	s_session_summary *summary, long player_index, long hopper_index);

/* Each player must belong to a listed machine. Levels fit in 7 bits and ratings in 30 bits. Either value
   can also be NONE, which the encoder represents with a clear presence bit. */
bool __fastcall session_summary_valid(const s_session_summary *summary);

/* Append a party and timestamp its arrival. The summary stays unchanged if it lacks room or already lists
   the machine or any of these players. */
bool __fastcall session_summary_add_machine(
	s_session_summary *summary, s_session_id *id, const XUID *group_id, long player_count,
	XUID *players, const long *hopper_ratings, const long *hopper_levels);

#endif
