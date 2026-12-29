/* These functions open, run and close a party or match and handle messages between its machines.
   Start at network_session_initialize, then network_session_host or network_session_join.
   network_session_run_state advances the session one tick at a time.

   Each member is a machine with up to four players. A peer is a member other than the host.
   A connection_index is the slot of the link connection that a message came in on.
   A channel_index is the slot of the observer's channel to a machine. The two numbers can differ.
   The leader chooses what to play. The host admits machines and sends everyone the roster and settings.
   It can also reserve places for players who have yet to join.
   In the names of these functions the roster is the membership and the settings are the parameters.
   A live session has reached the roster and settings stage. It stays live during departure,
   disbanding and host handoff. Joining, canceling a join, elections and disconnection fall outside it.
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
struct s_session_member_properties;
struct s_matchmaking_progress;
struct s_session_summary;

/* Returns the first member index matching the complete machine identity, including the current network address.
   All roster searches return the first matching index or NONE if the roster or entry is missing. */
long __fastcall network_session_find_member(
	c_network_game_session *session, const s_session_member_identity *identity);

/* Returns the first member index matching the six-byte machine address, or NONE.
   The address alone can match a returning member whose full identity has changed. */
long __fastcall network_session_find_member_by_machine(
	c_network_game_session *session, const s_machine_address *address);

/* Returns the player index for this online user ID (XUID), including its flags, or NONE. */
long __fastcall network_session_find_player(c_network_game_session *session, const XUID *identity);

/* Returns the member index for this address, or NONE. Requires an open session with a key. */
long __fastcall network_session_find_member_by_address(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Returns true if a joining or live peer recognizes its host's connection.
   A joining peer can do so before the first roster arrives. The host always returns false. */
bool __fastcall network_session_connection_is_host(c_network_game_session *session, long connection_index);

/* Removes a machine and its players after trying to send a disband notice.
   With a channel, it tries the machine's address and also the channel if established. */
void __fastcall network_session_disband_member(c_network_game_session *session, long member_index);

/* Sets the session mode (e_network_session_mode) on the host. On a change, the host saves
   the old mode and waits for each peer with a channel to confirm. */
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
	c_network_game_session *session, const s_session_member_properties *properties);

/* Requests a local player in a live session. Slots and controllers run from 0 through 3.
   The requests below to update or remove a player also require a live session.
   The host returns true if the slot holds the requested XUID and updates the controller,
   requested properties and voice flags even for the same XUID. A failed replacement can
   leave the slot empty. A peer returns true on preparing the request, even without a channel
   or if the host later refuses it. */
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

/* Requests a boot by member index and returns true if this machine is the host.
   Booting this machine disconnects it immediately. During disband or a host change,
   the request succeeds without removing a peer. */
bool __fastcall network_session_host_boot_member(c_network_game_session *session, long member_index);

/* Makes this machine the leader and returns true if it hosts a live session.
   The current leader need not ask. The call also succeeds if the host already leads. */
bool __fastcall network_session_host_become_leader(c_network_game_session *session);

/* Requests a successor and returns true only in the hosting state, even if none qualifies.
   The host plans to stay. It considers the named peer or, for NONE, all peers.
   A better host must report reachability to every member and have been sent the current roster and settings. */
bool __fastcall network_session_host_seek_successor(c_network_game_session *session, long peer_index);

/* Assigns s_player_properties to the player at this player index and returns true if a live host does so.
   The player's request stays unchanged. Assignments stop while disbanding or changing hosts. */
bool __fastcall network_session_host_set_player_properties(
	c_network_game_session *session, long player_index, const byte *properties);

/* Returns true while the host disbands the session, seeks a successor or waits for peers
   to confirm it as the new host after a handoff or election.
   The outgoing host can plan to stay in the session. */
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

/* Requests a matchmaking playlist, called a hopper, and returns true if this machine leads a live session.
   Supply an index from 0 through 15 or NONE to clear the selection. */
bool __fastcall network_session_parameters_set_hopper_index(c_network_game_session *session, long hopper_index);

/* Requests that the lobby's matchmaking status be cleared and returns true if this machine leads a live session.
   The supplied value is ignored. */
bool __fastcall network_session_parameters_clear_lobby_status_code(c_network_game_session *session, long unused_value);

/* Requests a new roster summary, the parties and players expected in a match, and returns true if the live
   session's leader supplies a valid summary or passes NULL to clear it. A peer can succeed before the host
   sees the request. The request leaves session membership unchanged. */
bool __fastcall network_session_parameters_set_summary(
	c_network_game_session *session, const s_session_summary *summary);

/* Requests a simulation kind and returns true if this machine leads a live session.
   The e_session_simulation_kind determines how the machines share the simulation when play starts. */
bool __fastcall network_session_parameters_set_simulation_kind(c_network_game_session *session, long simulation_kind);

/* Requests multiplayer rules and returns true if this machine leads a live session.
   No variant or an inactive engine clears the rules. */
bool __fastcall network_session_parameters_set_game_variant(
	c_network_game_session *session, const s_session_game_variant *variant);

/* Requests a session language and returns true if this machine leads a live session.
   The host can select English (zero) but ignores a peer's request for it. */
bool __fastcall network_session_parameters_set_language(c_network_game_session *session, long language);

/* Compares the session IDs and returns true if they differ, the session is closed or the destination is NULL. */
bool __fastcall network_session_id_differs(
	c_network_game_session *session, const s_session_join_destination *destination);

/* Requests a join destination, another session for all the party's machines to join. Returns true if a live
   session's leader names one or clears the destination with a null pointer. The current session cannot be
   its own destination. */
bool __fastcall network_session_parameters_set_join_destination(
	c_network_game_session *session, const s_session_join_destination *destination);

/* Sets the online round ID and returns true if this machine hosts a live session.
   A NULL ID clears the record of the round. The following settings also require a live host,
   even if another member leads. */
bool __fastcall network_session_host_set_round_id(c_network_game_session *session, const s_session_id *id);

/* Clears the stop request before a new search and returns true if this machine hosts a live session.
   The call succeeds even if nobody asked to stop. */
bool __fastcall network_session_host_clear_matchmaking_stop_request(c_network_game_session *session);

/* Sets the lobby's matchmaking status and returns true if this machine hosts a live session.
   Supply an e_matchmaking_status. Repeating the current status succeeds without a version change. */
bool __fastcall network_session_host_set_lobby_status_code(c_network_game_session *session, long status);

/* Publishes progress in the search or wait and returns true if this machine hosts a live session.
   An unchanged report also succeeds. */
bool __fastcall network_session_host_set_matchmaking_progress(
	c_network_game_session *session, const s_matchmaking_progress *progress);

/* Publishes or clears the roster summary and returns true if a live host receives a valid summary or NULL.
   NULL clears the summary. An invalid summary changes nothing. */
bool __fastcall network_session_host_set_summary(
	c_network_game_session *session, const s_session_summary *summary);

/* Handles a clock exchange and returns true if the host tries to queue a reply or a peer sets its offset.
   message_data points to the ID at the start of an s_network_message_time_synchronize.
   Unless leaving, the host answers requests from remote members and ignores the queue result.
   A joining or live peer uses the host's reply and its own receive time to compute two clock differences.
   Their average gives its offset in milliseconds. Other senders or message types return false. */
bool __stdcall network_session_handle_time_synchronize(
	const s_session_id *message_data, c_network_game_session *session, const s_network_address_and_port *address);

/* Returns true if both sessions are live and every player in the first is also in the second.
   The second may have extra players. */
bool __fastcall network_session_all_players_in_other_session(
	c_network_game_session *session, c_network_game_session *other);

/* Returns true if this is the saved address of the host that this machine is joining, whatever the port.
   Outside a join the answer is always false. */
bool __fastcall network_session_address_is_joining_host(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Returns true if this machine is canceling a join and the address matches the saved host address.
   The comparison ignores the port. */
bool __fastcall network_session_address_is_join_abort_host(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Puts a player in the given member's local slot and returns the player index, or NONE on refusal.
   The same XUID in the same slot keeps its index. The host refuses an XUID already in another slot.
   A different player leaves the requested slot before the host checks whether the replacement can join. */
long __fastcall network_session_add_local_player(
	c_network_game_session *session, long member_index, long slot, const XUID *identity);

/* Handles a countdown request and returns true if a live host recognizes the sender as a remote member.
   Only the leader can start or stop the timer. Other members can change or delay it.
   A request can succeed without changing the timer. */
bool __fastcall network_session_handle_countdown_timer(
	const s_network_message_countdown_timer *message, c_network_game_session *session, long connection_index);

/* Handles a disband notice and returns true if it comes from the host.
   The notice closes a pending join or counts as losing the host, which may start an election. */
bool __fastcall network_session_handle_session_disband(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Handles a boot notice and returns true if it comes from the host.
   The notice closes a pending join or disconnects this machine. */
bool __fastcall network_session_handle_session_boot(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Handles a machine's reply that it is not the host and always returns true.
   Only a reply from the host starts canceling a pending join or tells a live peer it lost its host. */
bool __fastcall network_session_handle_host_decline(c_network_game_session *session, long connection_index);

/* Marks a peer ready and returns true if a known remote peer confirms the new host during the transition.
   This clears the peer's need to reconnect. Other senders and replies outside the transition return false. */
bool __fastcall network_session_handle_peer_ready(c_network_game_session *session, long connection_index);

/* Answers a machine that announces itself on a newly opened channel. Returns true if the host accepts
   a known peer or a nonhost prepares a decline. The decline identifies the host only in a live session.
   A false result leaves the refusal to the dispatcher. */
bool __fastcall network_session_handle_peer_establish(c_network_game_session *session, long connection_index);

/* Handles a player refusal and always returns false. In a live session, records the identity
   only for a refusal from the host and a valid, empty local slot. */
bool __fastcall network_session_handle_player_refuse(
	c_network_game_session *session, const s_network_message_player_refuse *message, long connection_index);

/* Handles a removal request and returns true if the live host removes a player from a known remote
   member's local slot. An empty slot gives false. */
bool __fastcall network_session_handle_player_remove(
	c_network_game_session *session, long connection_index, const s_network_message_player_remove *message);

/* Marks a refusing peer as failed and returns true if a known remote member refuses during an election.
   Restart the wait for a stable choice if that peer previously agreed on the proposed host. */
bool __fastcall network_session_handle_election_refuse(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Records a machine's properties and returns true if a live host recognizes the remote sender.
   The first report makes the properties valid even if they match the defaults.
   Identical repeats succeed without advancing the roster version. */
bool __stdcall network_session_handle_peer_properties(
	c_network_game_session *session, long connection_index, const s_network_message_peer_properties *message);

/* Transfers leadership and returns true if the live host accepts the remote leader's choice of member.
   Naming the current leader again also succeeds. */
bool __stdcall network_session_handle_delegate_leader(
	c_network_game_session *session, long connection_index, const s_network_message_peer_identity *message);

/* Records a known remote peer's agreement and returns true if the successor's index and identity
   in its s_network_message_handoff match the host's current proposal.
   Repeated agreements succeed but count only once. */
bool __fastcall network_session_handle_host_handoff_acknowledge(
	c_network_game_session *session, long connection_index, const s_network_message_handoff *message);

/* Boots the member that the remote leader names. Returns true if the live host recognizes the sender as the
   leader and the named machine as another member. Naming the host itself disconnects it. During disband or
   a host change, the request succeeds without removing a peer. */
bool __stdcall network_session_handle_boot_machine(
	c_network_game_session *session, long connection_index, const s_network_message_peer_identity *message);

/* Closes the session when the saved host answers a pending join cancellation. Ignore the port. */
void __fastcall network_session_handle_join_abort_reply(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Handles a departure request and returns true if the host removes the member.
   The host tries to acknowledge first and notifies any listener afterward. During disband or a host
   change it keeps the roster and returns false. The outgoing host seeks another successor if its choice leaves.
   The new host records departures until the transition ends. */
bool __fastcall network_session_member_leave(c_network_game_session *session, long member_index);

/* Handles a settings request and returns true if the live host recognizes the remote sender and rejects
   neither a roster summary nor a destination. Any peer can set or clear the matchmaking stop request.
   The host ignores other changes from anyone but the leader, even when it returns true.
   Rejecting a roster summary or destination returns false but leaves other accepted changes in effect. */
bool __fastcall network_session_handle_parameters_request(
	const s_network_message_parameters_request *message, c_network_game_session *session,
	long connection_index);

/* Checks the host's proposal and returns true if the index and identity match a member other than
   the host in a live session. The peer saves and tries to echo the choice unless it is leaving
   and is the nominee. Outside a live session it calls leave and returns false. */
bool __stdcall network_session_handle_host_handoff(
	c_network_game_session *session, const s_network_message_handoff *message);

/* Updates a player's requested settings and returns true if the live host finds an occupied slot
   on the sending machine. An unchanged report succeeds without advancing the roster version. */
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

/* Registers a closed party or match and always returns true.
   The session list and observer use the same owner index. The key index selects the transport key slot. */
bool __fastcall network_session_initialize(
	c_network_game_session *session, long owner_index, s_network_observer *observer,
	s_network_session_list *session_list, long session_kind, long key_index, void *out_of_band_sender);

/* Starts joining another session and returns true when the peer enters the joining state.
   The peer still needs the host's first roster and settings.
   The peer first closes any open local session with a key and the destination ID.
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

/* Opens a public lobby and returns true if this machine starts hosting it as both host and leader.
   Network play needs a local address and a key. The host creates a key if either ID or key is missing.
   Offline play needs neither. Reservations last the given milliseconds, indefinitely for NONE
   or not at all for zero. The first failed reservation stops the rest but the call still succeeds. */
bool __stdcall network_session_host(
	c_network_game_session *session, long network_type, long uses_local_addresses,
	const XNKID *session_id, const XNKEY *key,
	long player_count, const XUID *identities, const long *hopper_levels,
	const s_session_id *party_session_id, long reservation_timeout);

/* Admits a machine and returns true if it gets a roster slot and channel or keeps them on an early retry.
   The host can also reserve places by XUID and playlist level for its party. Admission can succeed even
   if some reservations fail. The timeout is in milliseconds or NONE for no expiry.
   The host refuses a returning machine whose roster entry has no channel. During the grace period,
   a machine with the same full identity keeps its channel if its properties have yet to arrive.
   The rest of the request can differ. Otherwise the host removes the old roster entry before trying
   to attach a new channel. Only failure writes an e_join_refusal to refusal_reason. */
bool __stdcall network_session_admit_machine(
	c_network_game_session *session, const s_session_member_identity *identity, long player_count,
	const XUID *identities, const long *hopper_levels, bool reserves_places, long reservation_timeout,
	const s_session_id *party_session_id, long *refusal_reason);

/* Answers a join request and returns true only if the host admits the machine.
   A nonzero reason skips admission. On refusal the host tries to queue a reply.
   address_pointer points to the s_network_address_and_port to reply to, passed as a long. */
bool __fastcall network_session_reply_join_request(
	c_network_game_session *session, long address_pointer, const s_session_join_request *request, long refusal_reason);

/* Handles a host announcement and returns true if the sender is now the host.
   Peers try to confirm even repeated notices. The old host names its successor
   to the other peers before carrying out a pending departure. */
bool __stdcall network_session_handle_host_reestablish(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Handles an incoming join request and always returns true, including on refusal or deferral.
   The query header starts an s_network_message_joining_request. In the PC version the host silently drops
   a request if it cannot resolve the sender's address or the sender's identity differs from the request.
   A listener can defer or refuse a request, or ignore a repeat or an existing party's reservation
   request. Without one, the host tries admission immediately. Failed admission causes a refusal. */
bool __stdcall network_session_handle_join_request(
	c_network_game_session *session, const s_network_message_session_query *message,
	const s_network_address_and_port *address);

/* Handles an election proposal and returns true if the dispatcher should skip the refusal.
   A peer can compare the proposed host in an s_network_message_election with its own choice.
   A host can announce itself again to the sender. Ignoring the proposal also gives true.
   On false the dispatcher sends the returned reason and any host identity.
   The caller initializes has_host_identity to false. */
bool __stdcall network_session_handle_election(
	c_network_game_session *session, const s_network_address_and_port *address, const void *message,
	long *refusal_reason, bool *has_host_identity, s_session_member_identity *host_identity_out);

/* Applies the host's s_message_parameters_update and returns true if the peer installs the settings.
   The peer acknowledges the mode if asked. A failed merge counts as losing the host and returns false. */
bool __stdcall network_session_handle_parameters_update(c_network_game_session *session, const void *message);

/* Applies an s_membership_update and returns true if the roster and channel changes pass all checks.
   Base version NONE gives a full roster. Any other mismatch counts as a lost host.
   An inconsistent roster or failure to attach a channel closes the session. */
bool __stdcall network_session_handle_membership_update(c_network_game_session *session, const void *message);

/* Runs a session for one tick, unless it is closed or disconnected. Advances the state before checking for lost
   channels. Peers synchronize clocks with the host, which expires reservations and sends roster and settings
   updates. */
void __fastcall network_session_run_state(c_network_game_session *session);

#endif
