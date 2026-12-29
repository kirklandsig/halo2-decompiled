/* Operations on a session's roster, its reservations, the proposals for a new host and the list of parties
   for matchmaking.
   The host assigns players to machines, reserves open places and sends changes to the roster.
   If the host is lost, each peer that enters the election proposes a host in a peer map
   (s_session_peer_map in network_session_records.h). The functions here fill and update these maps.
   network_session_handle_election in network_session_host_and_peers.cpp compares them by roster version,
   number of reachable machines, upload bandwidth and member index.
   For matchmaking, the host lists parties and their players' levels and ratings in a separate summary
   (s_session_summary). The summary can include players still joining the session. */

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

/* Expires reservations older than their timeout in milliseconds. NONE disables the timeout. */
void __fastcall network_session_expire_reservations(c_network_game_session *session);

/* Returns the number of places open to players without reservations. The result can be negative.
   Joined players already count against the limit, so only unfilled active reservations cost extra places. */
long __fastcall network_session_get_open_slot_count(c_network_game_session *session);

/* Prepares the session for a new host. Keeps the roster but discards reservations and pending acknowledgements.
   Clearing the saved versions forces full updates. With reset_limits, restores the machine and player limits
   to 16 and advances the settings version. */
void __fastcall network_session_reset_membership(c_network_game_session *session, bool reset_limits);

/* Compares two s_network_session_membership blocks and writes an s_membership_update.
   Machines match by identity. A player stays with a moving machine if the XUID, session slot and local slot agree.
   A null previous_data gives a full roster including the leader. */
void __stdcall network_session_build_membership_update(
	c_network_game_session *session, const byte *current_data, const byte *previous_data, byte *update_bytes);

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

/* Starts an election by proposing this machine as host. participating_member_mask starts with this machine
   and gains peers as their valid proposals arrive. failed_member_mask starts with the former host alone.
   These masks use session member indices. The proposal's masks use its own machine order. */
void __fastcall network_session_enter_state_election(c_network_game_session *session);

/* Fills a peer map, an election proposal, with this machine as the proposed host. Returns this machine's
   session member index. This machine takes place zero in the map's machine list.
   The map also names the previous host and gives the roster version. */
long __fastcall network_session_build_peer_map(c_network_game_session *session, s_session_peer_map *map);

/* Return the last map slot with this machine address, or NONE. */
long __fastcall session_peer_map_find_machine(s_session_peer_map *map, const s_session_member_identity *member);

/* Records in a peer map that two machines can reach each other. Returns true if this adds a machine
   to the set the proposed host can reach. The two are the receiver and the sender of an election message,
   in either order. The map changes only if one of them is the proposed host. */
bool __fastcall session_peer_map_update_reachable(
	s_session_member_identity *first, s_session_peer_map *map, s_session_member_identity *second);

/* Records agreement on the proposed host and returns true when the vote changes.
   A new vote in favor counts even if the map is full and cannot record it.
   On true the caller restarts the election's stability timer. After a member fails, the remaining
   members must agree and the timer must expire before the proposed host takes over. */
bool __fastcall session_peer_map_set_agreement(
	s_session_peer_map *map, const s_session_member_identity *member, bool agrees);

/* These two lookups return the summary index or NONE. user_address points to an XUID. */
long __stdcall session_summary_find_player(s_session_summary *summary, long user_address);
long __stdcall session_summary_find_party(s_session_summary *summary, const s_session_id *id);

/* Returns true if any of these players is already in the summary. */
bool __fastcall session_summary_has_any_player(s_session_summary *summary, const XUID *users, long user_count);

/* Return the index of the first party in the summary with this clan ID, or NONE. */
long __fastcall session_summary_find_party_by_clan(s_session_summary *summary, const XUID *clan_id);

/* Return the highest playlist level in this party, or NONE if no player has one. */
long __fastcall session_summary_get_party_highest_level(s_session_summary *summary, long party_index);

/* Returns the player's matchmaking level, or NONE if unknown. A hopper is a matchmaking playlist.
   Playlist zero leaves the level unchanged. Other playlists raise it if needed to the bottom
   of the unbroken range of levels that can match the party's highest level. */
long __fastcall session_summary_get_adjusted_level(
	s_session_summary *summary, long player_index, long hopper_index);

/* Returns true if the counts, party indices, levels and ratings are in range. Each player must belong to a
   listed party. Levels fit in 7 bits and ratings in 30 bits. Either value can also be NONE, which the encoder
   represents with a clear presence bit. */
bool __fastcall session_summary_valid(const s_session_summary *summary);

/* Return true if the summary adds the party and all its players. Record the network time
   when the host adds the party to the summary.
   Return false and leave the summary unchanged if it lacks room or already lists the party or
   any of these players. clan_id is the party's shared clan ID, or zero. */
bool __fastcall session_summary_add_party(
	s_session_summary *summary, s_session_id *id, const XUID *clan_id, long player_count,
	XUID *players, const long *hopper_ratings, const long *hopper_levels);

#endif
