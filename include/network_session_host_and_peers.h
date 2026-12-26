/* The host keeps the session roster and settings in sync as machines join and leave. */

#ifndef NETWORK_SESSION_HOST_AND_PEERS_H
#define NETWORK_SESSION_HOST_AND_PEERS_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"

class c_network_game_session;
struct s_session_member_identity;
struct s_machine_address;
struct s_network_address_and_port;
struct s_network_message_mode_acknowledge;
struct s_session_id;
struct s_session_parameters;
struct s_session_summary;
struct s_session_game_variant;
struct s_session_join_destination;
struct s_network_message_countdown_timer;
struct s_network_message_player_refuse;
struct s_network_message_player_remove;
struct s_network_message_peer_properties;
struct s_network_message_peer_identity;
struct s_network_message_parameters_request;
struct s_network_message_handoff;
struct s_network_message_player_properties;
struct s_session_join_request;
struct s_network_observer;
struct s_network_message_session_query;

long __fastcall network_session_find_member(
	c_network_game_session *session, const s_session_member_identity *identity);

/* The machine address alone can match a returning member whose full identity has changed. */
long __fastcall network_session_find_member_by_machine(
	c_network_game_session *session, const s_machine_address *address);

long __fastcall network_session_find_player(c_network_game_session *session, const XUID *identity);
long __fastcall network_session_find_member_by_address(
	c_network_game_session *session, const s_network_address_and_port *address);

/* While joining, a peer can recognize the host's channel before the first membership update arrives. */
bool __fastcall network_session_channel_is_host(c_network_game_session *session, long remote_index);

void __fastcall network_session_disband_member(c_network_game_session *session, long member_index);

/* The host records the old mode and waits for every member with a channel to confirm the new one. */
void __fastcall network_session_set_mode(c_network_game_session *session, long mode);

/* The change count distinguishes a reply to this change from an old reply for the same mode. */
bool __fastcall network_session_handle_mode_acknowledge(
	c_network_game_session *session, const s_network_message_mode_acknowledge *message, long remote_index);

/* Closing releases the member channels and clears the live roster, game settings and reservations. */
void __fastcall network_session_close(c_network_game_session *session);

s_session_id *__fastcall network_session_get_id(c_network_game_session *session);
bool __fastcall network_session_channel_has_member(c_network_game_session *session, long channel_index);

/* Any member can ask to stop matchmaking. The host records the request for the party. */
bool __fastcall network_session_request_matchmaking_stop(c_network_game_session *session);

/* The host updates its own roster entry directly. A peer sends its machine's properties to the host. */
bool __fastcall network_session_set_local_properties(
	c_network_game_session *session, const s_session_parameters *properties);

/* On the host, success means the slot has a player. A peer can still receive a refusal after it submits
   the request. */
bool __fastcall network_session_player_add(
	c_network_game_session *session, long slot, const XUID *identity, long controller_index,
	const byte *properties, long voice_flags);

/* The player requests these settings. The host keeps the properties it assigns separately. */
bool __fastcall network_session_player_set_properties(
	c_network_game_session *session, const byte *properties, long slot, long volatile controller_index,
	long voice_flags);

/* A peer requests removal by local slot. Only the host checks that the slot is occupied. */
bool __fastcall network_session_player_remove(c_network_game_session *session, long slot);

/* A host that boots itself loses the session as any booted machine does. */
bool __fastcall network_session_host_boot_member(c_network_game_session *session, long member_index);

/* The host can take leadership without a request from the current leader. */
bool __fastcall network_session_host_become_leader(c_network_game_session *session);

/* Limit the search to one peer unless peer_index is NONE. The host plans to stay either way. */
bool __fastcall network_session_host_leave_to_peer(c_network_game_session *session, long peer_index);

/* The host assigns settings separately from player requests and skips changes during handoff or
   disbanding. */
bool __fastcall network_session_host_set_player_properties(
	c_network_game_session *session, long player_index, const byte *properties);

/* This test covers disbanding and both stages of host handoff, even when the host plans to stay. */
bool __fastcall network_session_is_leaving(c_network_game_session *session);

long __fastcall network_session_get_language(c_network_game_session *session);
long __fastcall network_session_get_maximum_players(c_network_game_session *session);

/* The leader chooses the mode. When the leader is a peer, the host must apply the request before the rest
   of the session sees it. */
bool __fastcall network_session_parameters_set_mode(c_network_game_session *session, long mode);

/* The leader selects the matchmaking playlist by index. */
bool __fastcall network_session_parameters_set_hopper_index(c_network_game_session *session, long hopper_index);

/* The leader can clear the lobby status. The supplied value is ignored. */
bool __fastcall network_session_parameters_clear_lobby_status_code(c_network_game_session *session, long unused_value);

/* The leader can publish a validated matchmaking roster or pass a null summary to clear it. */
bool __fastcall network_session_parameters_set_summary(
	c_network_game_session *session, const s_session_summary *summary);

/* The simulation kind determines which simulation mode each machine uses when the game starts. */
bool __fastcall network_session_parameters_set_simulation_kind(c_network_game_session *session, long simulation_kind);

/* The leader clears the multiplayer rules by supplying no variant or an inactive engine. */
bool __fastcall network_session_parameters_set_game_variant(
	c_network_game_session *session, const s_session_game_variant *variant);

/* The leader can set zero locally as host, but the host ignores zero in a peer's language request. */
bool __fastcall network_session_parameters_set_language(c_network_game_session *session, long language);

bool __fastcall network_session_id_differs(c_network_game_session *session, const s_session_join_destination *destination);

/* The leader can direct the party to another session or clear the destination with a null pointer. The
   current session cannot be its own destination. */
bool __fastcall network_session_parameters_set_join_destination(
	c_network_game_session *session, const s_session_join_destination *destination);

/* A null ID clears the host's record of the online round. */
bool __fastcall network_session_host_set_round_id(c_network_game_session *session, const s_session_id *id);

/* The host clears the previous stop request when setting up a matchmaking search. */
bool __fastcall network_session_host_clear_matchmaking_stop_request(c_network_game_session *session);

/* The host advances the settings version only when the lobby status code changes. */
bool __fastcall network_session_host_set_lobby_status_code(c_network_game_session *session, long status);

/* The host publishes the progress of the search or the wait for more players. */
bool __fastcall network_session_host_set_matchmaking_progress(c_network_game_session *session, const dword *progress);

/* The host can publish a valid roster summary or clear it with a null pointer even when another peer
   leads. */
bool __fastcall network_session_host_set_summary(
	c_network_game_session *session, const s_session_summary *summary);

/* The host echoes the request. The peer averages the two time differences to estimate the offset between
   its clock and the host's session clock. */
bool __stdcall network_session_handle_time_synchronize(
	const s_session_id *message_data, c_network_game_session *session, const s_network_address_and_port *address);

/* Every player in the first session must also be in the second. The second may have extra players. */
bool __fastcall network_session_players_match(c_network_game_session *session, c_network_game_session *other);

bool __fastcall network_session_channel_is_host_address(
	c_network_game_session *session, const s_network_address_and_port *address);
bool __fastcall network_session_address_is_leaving_host(
	c_network_game_session *session, const s_network_address_and_port *address);

/* A repeated request for the same player returns the existing index. A different player in that slot
   leaves before the host checks whether the replacement can join. */
long __fastcall network_session_add_local_player(
	c_network_game_session *session, long member_index, long slot, const XUID *identity);

/* The host uses the sender's channel to decide whether the request can start or stop the countdown. */
bool __fastcall network_session_handle_countdown_timer(
	const s_network_message_countdown_timer *message, c_network_game_session *session, long remote_index);

/* A disband notice cancels a pending join. An established peer treats it as a lost host and may elect a
   replacement. */
bool __fastcall network_session_handle_session_disband(
	c_network_game_session *session, const s_network_address_and_port *address);

/* A boot notice ends a pending join or records that the host expelled this machine. */
bool __fastcall network_session_handle_session_boot(
	c_network_game_session *session, const s_network_address_and_port *address);

/* A decline from the host cancels a pending join. An established peer may start an election. */
bool __fastcall network_session_handle_host_decline(c_network_game_session *session, long remote_index);

/* The new host marks each peer ready as it replies. Its own bit is set from the start. */
bool __fastcall network_session_handle_peer_ready(c_network_game_session *session, long remote_index);

/* The host accepts a known peer's channel. A peer replies with a decline and identifies the host if it has
   a live session. A false result leaves the refusal to the dispatcher. */
bool __fastcall network_session_handle_peer_establish(c_network_game_session *session, long remote_index);

/* A refusal applies only while the local slot is empty. This handler returns false even when it records
   the refused identity. */
bool __fastcall network_session_handle_player_refuse(
	c_network_game_session *session, const s_network_message_player_refuse *message, long remote_index);

/* The slot belongs to the sending machine. An empty slot makes the request fail. */
bool __fastcall network_session_handle_player_remove(
	c_network_game_session *session, long remote_index, const s_network_message_player_remove *message);

/* A peer that refuses the election drops out. Restart the stability timer if it had agreed on the
   proposed host. */
bool __fastcall network_session_handle_election_refuse(
	c_network_game_session *session, const s_network_address_and_port *address);

/* The first report marks the member's properties valid even if every value matches the defaults. */
bool __stdcall network_session_handle_peer_properties(
	c_network_game_session *session, long remote_index, const s_network_message_peer_properties *message);

/* The host accepts a request from the current leader even if it names the same leader again. */
bool __stdcall network_session_handle_delegate_leader(
	c_network_game_session *session, long remote_index, const s_network_message_peer_identity *message);

/* The reply counts only if both the index and identity match the proposed successor. */
bool __fastcall network_session_handle_host_handoff_acknowledge(
	c_network_game_session *session, long remote_index, const byte *message_data);

/* The leader may ask the host to remove another machine, including the host itself. */
bool __stdcall network_session_handle_boot_machine(
	c_network_game_session *session, long remote_index, const s_network_message_peer_identity *message);

/* While canceling a join, the peer ignores replies from addresses other than the saved host address. */
void __fastcall network_session_handle_join_abort_reply(
	c_network_game_session *session, const s_network_address_and_port *address);

/* Normally the host confirms a departure before removing the member. During a handoff it updates the
   candidate or departure mask and leaves the roster in place. */
bool __fastcall network_session_member_leave(c_network_game_session *session, long member_index);

/* Any peer can set or clear the matchmaking stop request. Other changes require the leader's channel. A
   rejected roster or destination leaves other accepted changes in effect. */
bool __fastcall network_session_handle_parameters_request(
	const s_network_message_parameters_request *message, c_network_game_session *session,
	long remote_index);

/* A peer remembers the proposed host and echoes its identity. A departing peer skips the reply if the
   proposal would make it the next host. */
bool __stdcall network_session_handle_host_handoff(
	c_network_game_session *session, const s_network_message_handoff *message);

/* The host accepts an unchanged report without advancing the roster version. */
bool __fastcall network_session_handle_player_properties(
	c_network_game_session *session, long remote_index,
	const s_network_message_player_properties *message);

/* Returns an e_join_refusal. Zero lets the request proceed. A known member skips the capacity checks. */
long __fastcall network_session_evaluate_join_request(
	c_network_game_session *session, const s_session_join_request *request);

/* The new host counts itself as ready and asks peers to confirm the change. It can look for a better host
   once the transition settles. */
void __stdcall network_session_become_host(c_network_game_session *session, bool should_find_better_host);

/* The owner index selects the same slot in the session list and in the channel observer. The session stays
   closed until it hosts a game or starts joining one. */
bool __fastcall network_session_initialize(
	c_network_game_session *session, long owner_index, s_network_observer *observer,
	c_network_game_session **sessions, long session_kind, long key_index, void *out_of_band_sender);

/* A join closes any previous copy of the same session and opens a channel to the remote host. Success means
   the join has started. */
bool __stdcall network_session_join(
	c_network_game_session *session, long network_type, long uses_local_addresses, const XNKID *kid, const XNKEY *key,
	const s_session_member_identity *host, long player_count, const XUID *identities,
	const long *hopper_levels, const long *hopper_ratings, bool reserves_places, long timeout,
	const s_session_id *party_session_id, const void *matchmaking_details);

/* A new session starts with this machine as both host and leader. The timeout of the places it reserves is in
   milliseconds. NONE holds them for good and zero reserves none. */
bool __stdcall network_session_host(
	c_network_game_session *session, long network_type, long uses_local_addresses, const XNKID *kid, const XNKEY *key,
	long player_count, const XUID *identities, const long *hopper_levels,
	const s_session_id *party_session_id, long timeout);

/* The host refuses a retry if the existing member lacks a channel. A false result sets the reason, an
   e_join_refusal. */
bool __stdcall network_session_admit_machine(
	c_network_game_session *session, const s_session_member_identity *identity, long player_count,
	const XUID *identities, const long *hopper_levels, bool reserve, long timeout,
	const s_session_id *party_session_id, long *reason);

/* A nonzero reason refuses the join immediately. If admission fails later, the host sends the reason it
   received from network_session_admit_machine. */
bool __fastcall network_session_reply_join_request(
	c_network_game_session *session, long address, const s_session_join_request *request, long reason);

/* A peer confirms the new host and resumes normal updates. The former host announces the successor to the
   other members before following through on a pending departure. */
bool __stdcall network_session_handle_host_reestablish(
	c_network_game_session *session, const s_network_address_and_port *address);

/* The listener can queue a request that passes the host's checks. Without a listener, the host replies
   immediately. A failed check always gets an immediate refusal. */
bool __stdcall network_session_handle_join_request(
	c_network_game_session *session, const s_network_message_session_query *message,
	const s_network_address_and_port *address);

/* An election compares the proposed hosts or prompts the current host to reestablish contact. */
bool __stdcall network_session_handle_election(
	c_network_game_session *session, const s_network_address_and_port *address, const void *message,
	long *reason, bool *has_identity, s_session_member_identity *identity);

/* The peer installs the host's settings and confirms a mode change if asked. An invalid update has the
   same effect as losing the host. */
bool __stdcall network_session_handle_parameters_update(c_network_game_session *session, const void *message);

/* The peer moves members and channels to their new indices and updates each player's member index. A
   mismatched base version counts as a lost host. An inconsistent roster closes the session. */
bool __stdcall network_session_handle_membership_update(c_network_game_session *session, const void *message);

/* Each tick advances the session state before checking for lost channels. Peers keep their clocks in sync
   with the host, which expires reservations and sends roster and settings updates. */
void __fastcall network_session_run_state(c_network_game_session *session);

#endif
