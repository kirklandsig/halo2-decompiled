/* These functions open, run and close a party or match and handle messages between its machines.
   Start at network_session_initialize, then network_session_host or network_session_join.
   network_session_run_state advances the session one tick at a time.

   Each member is a machine with up to four players. A peer is a member other than the host.
   The leader chooses what to play. The host admits machines and sends everyone the roster and settings.
   The host can hand the game to a peer. If it disappears, the peers can elect a new host.
   The session closes if they cannot agree in time. */

#ifndef NETWORK_SESSION_HOST_AND_PEERS_H
#define NETWORK_SESSION_HOST_AND_PEERS_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"

class c_network_game_session;
struct s_machine_address;
struct s_network_address_and_port;
struct s_network_message_countdown_timer;
struct s_network_message_handoff;
struct s_network_message_mode_acknowledge;
struct s_network_message_parameters_request;
struct s_network_message_peer_identity;
struct s_network_message_peer_properties;
struct s_network_message_player_properties;
struct s_network_message_player_refuse;
struct s_network_message_player_remove;
struct s_network_message_session_query;
struct s_network_observer;
struct s_network_session_list;
struct s_session_game_variant;
struct s_session_id;
struct s_session_join_destination;
struct s_session_join_request;
struct s_session_member_identity;
struct s_session_parameters;
struct s_session_summary;

/* Returns the first member index matching the complete machine identity, including the current network address.
   All roster searches return the first matching index or NONE if the roster or entry is missing. */
long __fastcall network_session_find_member(
	c_network_game_session *session, const s_session_member_identity *identity);

/* Returns the first member index matching the six-byte machine address, or NONE.
   The address alone can match a returning member whose full identity has changed. */
long __fastcall network_session_find_member_by_machine(
	c_network_game_session *session, const s_machine_address *address);

/* Returns the session index of the player with this XUID, including its flags, or NONE. */
long __fastcall network_session_find_player(c_network_game_session *session, const XUID *identity);

/* Returns the member that sends from this address, or NONE. Without a session key the address cannot be
   turned into the full machine identity that the search needs. */
long __fastcall network_session_find_member_by_address(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Returns true if the connection leads to the host, always false on the host itself. A peer can recognize
   the host's connection even while waiting for the first roster. */
bool __fastcall network_session_channel_is_host(c_network_game_session *session, long connection_index);

/* Send a disband notice to the selected member and remove that machine and its players. */
void __fastcall network_session_disband_member(c_network_game_session *session, long member_index);

/* Changes the session mode (e_network_session_mode) on the host, which saves the old mode and waits for each
   peer with a channel to confirm. */
void __fastcall network_session_set_mode(c_network_game_session *session, long mode);

/* Counts a reply and returns true if the peer still owes it for the current mode and change count.
   The last outstanding reply ends the wait. */
bool __fastcall network_session_handle_mode_acknowledge(
	c_network_game_session *session, const s_network_message_mode_acknowledge *message, long connection_index);

/* Leave an open session and release its channels and key. Clear the roster, settings and reservations. */
void __fastcall network_session_close(c_network_game_session *session);

/* Return the session's own ID, or NULL if the session is closed or has no key. */
s_session_id *__fastcall network_session_get_id(c_network_game_session *session);

/* Returns true if an initialized member uses this observer channel. NONE returns false. */
bool __fastcall network_session_channel_has_member(c_network_game_session *session, long channel_index);

/* Requests a stop to matchmaking and returns true if the session is live. Any member can ask.
   The host records the request for the party. A peer can return true without a channel to the host. */
bool __fastcall network_session_request_matchmaking_stop(c_network_game_session *session);

/* Reports this machine's properties and returns true if the session is live.
   The host updates its own roster entry directly. A peer can return true without a channel to the host. */
bool __fastcall network_session_set_local_properties(
	c_network_game_session *session, const s_session_parameters *properties);

/* Adds a local player and returns true if the host fills the slot or a live peer prepares the request.
   Local slots and controllers run from 0 through 3. The player requests below require a live session.
   A peer can return true without a channel or receive a refusal later. On the host, success means the
   slot holds this XUID and the host copies the requested s_player_properties and voice flags.
   A failed replacement can leave the slot empty. */
bool __fastcall network_session_player_add(
	c_network_game_session *session, long slot, const XUID *identity, long controller_index,
	const byte *properties, long voice_flags);

/* Updates a player's request and returns true if the host updates an occupied slot or a live peer
   prepares the request. The request covers the controller, requested s_player_properties and voice flags.
   The host leaves the settings it assigned untouched. */
bool __fastcall network_session_player_set_properties(
	c_network_game_session *session, const byte *properties, long slot, long volatile controller_index,
	long voice_flags);

/* Requests removal by local slot and returns true if the host removes a player or a live peer
   prepares the request. Only the host checks that the slot is occupied. */
bool __fastcall network_session_player_remove(c_network_game_session *session, long slot);

/* Boots a member by index if this machine is the host. Booting this machine disconnects it immediately.
   Returns true for a host, even when disbanding or a handoff prevents removing a peer. */
bool __fastcall network_session_host_boot_member(c_network_game_session *session, long member_index);

/* Makes this machine the leader if it is the host, without a request from the current leader. Succeeds if the
   host already leads. */
bool __fastcall network_session_host_become_leader(c_network_game_session *session);

/* Requests a successor and returns true only in the hosting state, even if no peer can take over.
   The host considers the named peer or, for NONE, the best of all peers. It plans to stay as a peer. */
bool __fastcall network_session_host_seek_successor(c_network_game_session *session, long peer_index);

/* The host assigns s_player_properties by roster index without changing the player's request.
   Assignments stop while disbanding or changing hosts. */
bool __fastcall network_session_host_set_player_properties(
	c_network_game_session *session, long player_index, const byte *properties);

/* Returns true only while disbanding or in either stage of host handoff, even if this machine plans to stay. */
bool __fastcall network_session_is_ending_or_moving(c_network_game_session *session);

/* Returns the live session's language, or this machine's own without a live session. */
long __fastcall network_session_get_language(c_network_game_session *session);

/* Return the live session's limit or MAXIMUM_PLAYERS_PER_SESSION without a live session. */
long __fastcall network_session_get_maximum_players(c_network_game_session *session);

/* Requests a session mode and returns true if this machine leads a live session.
   Only the leader of a live session can request the settings below. A leader hosting the session
   applies them directly. A peer can return true even if it has no channel to send the request to the host.
   A mode change starts a new round of acknowledgements. */
bool __fastcall network_session_parameters_set_mode(c_network_game_session *session, long mode);

/* Select a matchmaking playlist by index (0 through 15) or clear the selection with NONE. */
bool __fastcall network_session_parameters_set_hopper_index(c_network_game_session *session, long hopper_index);

/* The leader can clear the lobby status. The supplied value is ignored. */
bool __fastcall network_session_parameters_clear_lobby_status_code(c_network_game_session *session, long unused_value);

/* Requests a matchmaking roster change and returns true if the live session's leader supplies
   a valid summary or passes NULL to clear it. A peer can succeed before the host sees the request. */
bool __fastcall network_session_parameters_set_summary(
	c_network_game_session *session, const s_session_summary *summary);

/* Choose how the machines share the simulation when play starts (e_session_simulation_kind). */
bool __fastcall network_session_parameters_set_simulation_kind(c_network_game_session *session, long simulation_kind);

/* Set the multiplayer rules. No variant or an inactive engine clears them. */
bool __fastcall network_session_parameters_set_game_variant(
	c_network_game_session *session, const s_session_game_variant *variant);

/* Set the session's language. A leader that is the host can set zero, but the host ignores zero in a
   peer's language request. */
bool __fastcall network_session_parameters_set_language(c_network_game_session *session, long language);

/* True if the session is closed, the destination is NULL or the session IDs differ. */
bool __fastcall network_session_id_differs(
	c_network_game_session *session, const s_session_join_destination *destination);

/* The leader can direct the party to another session or clear the destination with a null pointer. The
   current session cannot be its own destination. */
bool __fastcall network_session_parameters_set_join_destination(
	c_network_game_session *session, const s_session_join_destination *destination);

/* Sets the online round ID and returns true if this machine hosts a live session.
   A NULL ID clears the record of the round. The following settings also require a live host,
   even if another member leads. */
bool __fastcall network_session_host_set_round_id(c_network_game_session *session, const s_session_id *id);

/* Clear the stop request before a new search. Succeeds even if nobody asked to stop. */
bool __fastcall network_session_host_clear_matchmaking_stop_request(c_network_game_session *session);

/* Set the e_matchmaking_status. Repeating the current status succeeds without a version change. */
bool __fastcall network_session_host_set_lobby_status_code(c_network_game_session *session, long status);

/* Publish an s_session_property_value for the search or wait. An unchanged report also succeeds. */
bool __fastcall network_session_host_set_matchmaking_progress(c_network_game_session *session, const dword *progress);

/* Publish a valid roster summary or pass NULL to clear it. An invalid summary leaves the roster alone. */
bool __fastcall network_session_host_set_summary(
	c_network_game_session *session, const s_session_summary *summary);

/* Handles either half of a clock exchange. message_data points to the ID at the start of an
   s_network_message_time_synchronize. A host answers a member's request unless leaving. A peer averages both
   clock differences for its offset in milliseconds. Returns false for other senders or message types. */
bool __stdcall network_session_handle_time_synchronize(
	const s_session_id *message_data, c_network_game_session *session, const s_network_address_and_port *address);

/* Returns true if both sessions are live and every player in the first is also in the second.
   The second may have extra players. */
bool __fastcall network_session_players_match(c_network_game_session *session, c_network_game_session *other);

/* Returns true if this is the saved address of the host that this machine is joining, whatever the port.
   Outside a join the answer is always false. */
bool __fastcall network_session_address_is_joining_host(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Returns true if this machine is canceling a join and the address matches the saved host address.
   The comparison ignores the port. */
bool __fastcall network_session_address_is_leaving_host(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Puts a player in the given member's local slot and returns the player index, or NONE on refusal. The same
   XUID keeps its index. A different player leaves the slot before the host checks whether the replacement can
   join. */
long __fastcall network_session_add_local_player(
	c_network_game_session *session, long member_index, long slot, const XUID *identity);

/* Handles a countdown request and returns true if a live host recognizes the sender as a remote member.
   Only the leader can start or stop the timer. A player can delay a running countdown.
   A request can succeed without changing the timer. */
bool __fastcall network_session_handle_countdown_timer(
	const s_network_message_countdown_timer *message, c_network_game_session *session, long connection_index);

/* Acts on a notice that the session is disbanded, from the host only. Closes a pending join or treats the
   host as lost, which may start an election. */
bool __fastcall network_session_handle_session_disband(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Acts on a notice that this machine is booted, from the host only. Closes a pending join or disconnects. */
bool __fastcall network_session_handle_session_boot(
	c_network_game_session *session, const s_network_address_and_port *address);

/* A decline from the host cancels a pending join or tells a peer it lost its host. Always returns
   true, even for a decline from another machine. */
bool __fastcall network_session_handle_host_decline(c_network_game_session *session, long connection_index);

/* Marks a peer ready and returns true if a known remote peer confirms the new host during the transition.
   This clears the peer's need to reconnect. Other senders and replies outside the transition return false. */
bool __fastcall network_session_handle_peer_ready(c_network_game_session *session, long connection_index);

/* Handles a channel announcement and returns true if this machine accepts the channel or sends a decline.
   The host accepts a known peer's channel. A peer declines and identifies the host if it has a live session.
   A false result leaves the refusal to the dispatcher. */
bool __fastcall network_session_handle_peer_establish(c_network_game_session *session, long connection_index);

/* Records that the host refused a local player. A refusal applies only while the local slot is empty.
   This handler returns false even when it records the refused identity. */
bool __fastcall network_session_handle_player_refuse(
	c_network_game_session *session, const s_network_message_player_refuse *message, long connection_index);

/* The host removes the player from the sender's local slot. Return false if the slot is empty. */
bool __fastcall network_session_handle_player_remove(
	c_network_game_session *session, long connection_index, const s_network_message_player_remove *message);

/* Marks a refusing peer as failed and returns true if a known remote member refuses during an election.
   Restart the wait for a stable choice if that peer previously agreed on the proposed host. */
bool __fastcall network_session_handle_election_refuse(
	c_network_game_session *session, const s_network_address_and_port *address);

/* The host stores the sending machine's properties in the roster. The first report makes them valid even if
   they match the defaults. Identical repeats succeed without advancing the roster version. */
bool __stdcall network_session_handle_peer_properties(
	c_network_game_session *session, long connection_index, const s_network_message_peer_properties *message);

/* The host makes another member the leader if the current leader asks. Naming the current leader again also
   succeeds. */
bool __stdcall network_session_handle_delegate_leader(
	c_network_game_session *session, long connection_index, const s_network_message_peer_identity *message);

/* Count a peer's reply only if the index and identity in its s_network_message_handoff both match
   the proposed successor. */
bool __fastcall network_session_handle_host_handoff_acknowledge(
	c_network_game_session *session, long connection_index, const byte *message_data);

/* Handles a boot request and returns true if the live host recognizes the remote leader and its target
   is another member. The target can be the host itself. A handoff or disband can prevent peer removal
   even when the request succeeds. */
bool __stdcall network_session_handle_boot_machine(
	c_network_game_session *session, long connection_index, const s_network_message_peer_identity *message);

/* Closes the session when the saved host answers a pending join cancellation. Ignore the port. */
void __fastcall network_session_handle_join_abort_reply(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Acknowledge the departure, remove the member and notify the listener. While disbanding or changing
   hosts, keep the roster and return false. If the chosen successor leaves, restart the search. */
bool __fastcall network_session_member_leave(c_network_game_session *session, long member_index);

/* Handles a settings request and returns true if the live host recognizes the remote sender and rejects
   neither a roster summary nor a destination. Any peer can set or clear the matchmaking stop request.
   The host ignores other changes from anyone but the leader, even when it returns true.
   Rejecting a roster summary or destination returns false but leaves other accepted changes in effect. */
bool __fastcall network_session_handle_parameters_request(
	const s_network_message_parameters_request *message, c_network_game_session *session,
	long connection_index);

/* Checks the host's proposal and returns true if it identifies a known member other than the host
   in a live session. The machine remembers the choice and echoes it. A departing machine nominated
   as successor does neither but still returns true. Outside a live session it calls leave and returns false. */
bool __stdcall network_session_handle_host_handoff(
	c_network_game_session *session, const s_network_message_handoff *message);

/* The host updates an occupied slot on the sending machine. An unchanged report succeeds without
   advancing the roster version. */
bool __fastcall network_session_handle_player_properties(
	c_network_game_session *session, long connection_index,
	const s_network_message_player_properties *message);

/* Checks whether the host can take a joining machine and returns an e_join_refusal. Zero lets the request
   proceed. Only a full identity match skips capacity and reservation checks, but the session must still be
   accepting joins. */
long __fastcall network_session_evaluate_join_request(
	c_network_game_session *session, const s_session_join_request *request);

/* Makes this machine the host. A lone member starts hosting immediately. Otherwise the new host counts itself
   as ready and asks the peers to confirm. It can look for a better host once the transition settles. */
void __stdcall network_session_become_host(c_network_game_session *session, bool should_find_better_host);

/* Registers a closed party or match with the session list and observer under the same owner index.
   The key index selects its transport key slot. Always returns true. */
bool __fastcall network_session_initialize(
	c_network_game_session *session, long owner_index, s_network_observer *observer,
	s_network_session_list *session_list, long session_kind, long key_index, void *out_of_band_sender);

/* Starts joining another session and returns true once the join starts. The peer still needs the host's
   first roster and settings. The attempt closes any local copy of the destination session first.
   Joining needs secure addresses. With uses_local_addresses set, the host's address cannot be found and the
   join fails. Each player supplies an XUID, playlist level and rating. Missing levels and ratings are NONE.
   The request takes up to MAXIMUM_PLAYERS_PER_SESSION players and optional s_matchmaking_join_details.
   If reserving places, the timeout is in milliseconds or NONE to hold them indefinitely. */
bool __stdcall network_session_join(
	c_network_game_session *session, long network_type, long uses_local_addresses,
	const XNKID *session_id, const XNKEY *key,
	const s_session_member_identity *host, long player_count, const XUID *identities,
	const long *hopper_levels, const long *hopper_ratings, bool reserves_places, long reservation_timeout,
	const s_session_id *party_session_id, const void *matchmaking_details);

/* Open a public lobby with this machine as host and leader. Network play needs a local address and
   a key. Create a key if either ID or key is missing. Reserve places for the listed players for the given
   milliseconds, indefinitely for NONE or not at all for zero. */
bool __stdcall network_session_host(
	c_network_game_session *session, long network_type, long uses_local_addresses,
	const XNKID *session_id, const XNKEY *key,
	long player_count, const XUID *identities, const long *hopper_levels,
	const s_session_id *party_session_id, long reservation_timeout);

/* Admits a machine and returns true if it gets a roster slot and channel or keeps them on an early retry.
   The host can also reserve places by XUID and playlist level for its party. Admission can succeed even
   if some reservations fail. The timeout is in milliseconds or NONE for no expiry.
   The host refuses a returning machine whose roster entry has no channel. An exact duplicate during the
   initial wait for properties succeeds with the existing channel. Any other returning machine loses its old
   roster entry before the host tries to attach a new channel. Only failure writes an e_join_refusal
   to refusal_reason. */
bool __stdcall network_session_admit_machine(
	c_network_game_session *session, const s_session_member_identity *identity, long player_count,
	const XUID *identities, const long *hopper_levels, bool reserves_places, long reservation_timeout,
	const s_session_id *party_session_id, long *refusal_reason);

/* Admits the machine that asked to join or sends it a refusal. Returns true only if the host admits it. A
   nonzero refusal reason skips admission. The reply address is a pointer to s_network_address_and_port passed
   as a long. */
bool __fastcall network_session_reply_join_request(
	c_network_game_session *session, long address, const s_session_join_request *request, long refusal_reason);

/* Accepts a machine that announces itself as the new host. Confirms the host even on a repeated notice. The old
   host names its successor to the other peers before carrying out a pending departure. Returns false if the
   sender is not the resulting host. */
bool __stdcall network_session_handle_host_reestablish(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Handles an incoming join request and always returns true, including on refusal or deferral.
   The query header starts an s_network_message_join_request. A listener can defer an eligible request.
   Otherwise the host replies immediately. */
bool __stdcall network_session_handle_join_request(
	c_network_game_session *session, const s_network_message_session_query *message,
	const s_network_address_and_port *address);

/* Answers a peer that has lost the host. Compares the host it proposes in an s_network_message_election or
   restores contact with the current host. True suppresses a refusal, even for an ignored proposal. On false the
   dispatcher sends the returned reason and any host identity. The caller initializes has_host_identity to
   false. */
bool __stdcall network_session_handle_election(
	c_network_game_session *session, const s_network_address_and_port *address, const void *message,
	long *refusal_reason, bool *has_host_identity, s_session_member_identity *host_identity_out);

/* Apply the host's s_message_parameters_update and acknowledge the mode if asked. A failed merge
   counts as losing the host and returns false. */
bool __stdcall network_session_handle_parameters_update(c_network_game_session *session, const void *message);

/* Applies an s_membership_update and returns true if the roster and channel changes pass all checks.
   A mismatched base version counts as a lost host. An inconsistent roster or failure to attach
   a channel closes the session. All three failures return false. */
bool __stdcall network_session_handle_membership_update(c_network_game_session *session, const void *message);

/* Runs a session for one tick, unless it is closed or disconnected. Advances the state before checking for lost
   channels. Peers synchronize clocks with the host, which expires reservations and sends roster and settings
   updates. */
void __fastcall network_session_run_state(c_network_game_session *session);

#endif
