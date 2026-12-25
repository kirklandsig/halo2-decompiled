/* A session gives each machine up to four player slots and reserves places for players still joining. */

#ifndef NETWORK_SESSION_MEMBERSHIP_H
#define NETWORK_SESSION_MEMBERSHIP_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"

class c_network_game_session;
struct s_session_peer_map;
struct s_session_member_header;
struct s_session_summary;
struct s_session_id;

/* The caller supplies both the session-wide player index and the slot on the player's machine. Only the
   host marks a matching reservation as filled. */
void __fastcall network_session_add_player(
	c_network_game_session *session, long member_index, const XUID *xuid, long player_index, long slot);

/* An active reservation holds the player's place again after the player leaves. */
void __fastcall network_session_remove_player(c_network_game_session *session, long player_index);

/* A change of host keeps the roster but discards reservations and pending acknowledgements. Clearing the
   saved versions makes the next membership and settings updates complete copies. */
void __fastcall network_session_reset_membership(c_network_game_session *session, bool reset_limits);

/* State 10 keeps the disconnect reason for the session manager. Reason 1 means the member was booted. */
void __fastcall network_session_disconnect(c_network_game_session *session, long reason);

/* Losing the selected successor cancels the proposal and restarts the search timer. */
void __fastcall network_session_clear_peer(c_network_game_session *session, long peer_index);

/* A change of connection clears local player refusals and lets the next clock request go out at once. */
void __fastcall network_session_reset_refusals_and_clock(c_network_game_session *session);

/* The first proposal names this machine as host and puts it in slot zero of its own map. The local_member
   field identifies the previous host so peers can recognize the same election. */
long __fastcall network_session_build_peer_map(c_network_game_session *session, s_session_peer_map *map);

/* The timeout is in milliseconds. A reservation with a timeout of NONE never expires. */
void __fastcall network_session_expire_reservations(c_network_game_session *session);

/* Joined players already count against the limit, so only unfilled reservations cost extra slots. */
long __fastcall network_session_get_open_slot_count(c_network_game_session *session);

long __fastcall session_peer_map_find_machine(s_session_peer_map *map, const s_session_member_header *member);

/* The second argument points to a user ID. The result is the player's summary index or NONE. */
long __stdcall session_summary_find_player(void *p, long a);

/* Matchmaking uses the highest level on this machine to calculate the lowest compatible level. */
long __fastcall session_summary_get_machine_highest_value(s_session_summary *summary, long machine_index);

long __fastcall session_summary_find_machine_user(s_session_summary *summary, const XUID *user);

/* Each player must belong to a listed machine. Levels fit in 7 bits and ratings in 30 bits. Either value
   can also be NONE, which the encoder represents with a clear presence bit. */
bool __fastcall session_summary_valid(const s_session_summary *summary);

void __fastcall network_session_remove_player_and_update(c_network_game_session *session, long player_index);

/* State 5 is normal hosting. A peer taking over as host starts with fresh limits and waits for every
   member with a channel to confirm the current mode. */
void __fastcall network_session_enter_state_5(c_network_game_session *session);

/* The election starts with the local proposal. The two masks become the pending and failed member sets in
   network_session_update_election. */
void __fastcall network_session_enter_state_9(c_network_game_session *session);

/* The machine and all its players must fit and be new to the summary. The last two arrays supply the
   players' ratings and levels, in that order. */
bool __fastcall session_summary_add_machine(
	s_session_summary *summary, s_session_id *id, const XUID *machine_user, long player_count,
	XUID *players, const long *values288, const long *values248);

/* An exchange between two peers adds evidence of reachability only if one is the proposed host. The result
   is true when the other peer gains a bit in the map. */
bool __fastcall session_peer_map_update_reachable(
	s_session_member_header *a, s_session_peer_map *map, s_session_member_header *b);

/* Peers use changes in agreement on the proposed host to restart the election's stability timer. Adding a
   new connection reports success even when the machine list is full and cannot record it. */
bool __fastcall session_peer_map_set_connected(
	s_session_peer_map *map, const s_session_member_header *member, bool connected);

/* For a nonzero playlist index, a player's level can rise to the lowest level that can match the highest
   level on the same machine. An unknown level stays unknown. */
long __fastcall session_summary_get_player_value(
	s_session_summary *summary, long player_index, long variant_index);

/* The host matches machines by identity so that moving a member preserves its players. With no previous
   list, the update introduces every member and player and names the leader. */
void __stdcall network_session_build_membership_update(
	c_network_game_session *session, const byte *current, const byte *previous, byte *update);

#endif
