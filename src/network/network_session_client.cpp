// @flags /O2 /Ob1 /Gr
/* How a machine or a whole party moves into another session, and how a match host queues the requests it gets.
   A session is a party or a match. Each member is one machine with up to four players. The host keeps the roster and
   the settings. A peer is any other machine. The leader chooses where the party goes and can be a peer.
   A live session has a roster and settings. A host election falls outside the live states.
   To follow a join, start at c_session_state_joining::update in session_states.cpp, which every moving machine runs.
   For a friend's session, session_state_joining_update_lookup first finds the destination. A machine without a party
   goes on in session_state_joining_update_alone, a party in session_state_joining_update_with_party, which takes
   the step from the party's mode. All three are near the end of this file.
   A party moves in four steps, which stand in another order in this file. The host reserves places
   (session_state_joining_reserve_for_party), waits for its own link to the target
   (session_state_joining_start_party_transfer) and lets the other machines follow
   (session_state_joining_transfer_party). Then session_state_joining_check_ready tells each machine when
   c_session_state_joining::update can switch it from the old party to the target.
   To follow a request at the match host, start at c_session_client::session_client_receive_join_request in
   session_states.cpp, which checks the request and queues it. session_client_update_requests in
   session_client_requests.cpp then works through the queue once per update.
   Despite its name, a c_session_client serves the match host, not the machine that joins. It holds the queue.
   The queue itself is here, in the functions named session_client_...
   The file also builds the roster of the next game (network_session_build_game_roster), sets up the session manager
   with its joining and matchmaking states, and reacts to a lost network link (network_sessions_on_link_lost). */

#include "network_session_description.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "globals.h"
#include "session_states.h"
#include "network_session_summary.h"
#include "party_and_match_sessions.h"
#include "network_configuration_records.h"
#include "online_tasks.h"
#include "window_channels.h"
#include "dialog_screens.h"
#include "network_session_membership.h"
#include "network_session_host_and_peers.h"
#include "record_pool.h"
#include "network_session_leave_query.h"
#include "session_channel_observer.h"
#include "window_manager.h"
#include "window_manager_events.h"
#include "dialog_callbacks.h"
#include "pause_game.h"
#include "session_lobby.h"
#include "online_session_search.h"
#include "game_loop.h"

// Cancels the reservations for a party session ID and returns the number released.
// The definition is in network_session_membership.cpp. The noinline declaration matches the original's code.
__declspec(noinline) long network_session_cancel_reservations(c_network_game_session *session, const s_session_id *id);

/* Takes a party out of the match: its other machines, the places reserved for it and its entry in the roster
   summary, the host's list of the parties expected in the match. This machine itself always stays.
   Each removal can shift the member indices, so the client looks up each machine again by identity.
   A session that is disbanding or changing hosts keeps its members. Only a live host can publish the shorter
   summary. It also loses the clan IDs of the parties that remain. */
// @retail 0x6d380
void __stdcall session_client_remove_party(c_session_client *client, const s_session_id *id)
{
	{
		c_network_game_session *session = client->session;
		long local_index = session->local_member_index;
		long found = 0;
		long count = session->member_count;
		s_session_member_identity identities[MAXIMUM_PLAYERS_PER_SESSION];
		for (long i = 0; i < count; i++)
		{
			if (i != local_index && !memcmp(&session->members[i].party_session_id, id, sizeof(*id)))
			{
				memcpy(&identities[found], &session->members[i].identity, sizeof(identities[found]));
				found++;
			}
		}
		if (found > 0)
		{
			long remaining = found;
			s_session_member_identity *identity = identities;
			do
			{
				session = client->session;
				long index = network_session_find_member(session, identity);
				if (index != NONE && index != session->local_member_index &&
					session->state != _network_session_state_host_handoff &&
					session->state != _network_session_state_disbanding &&
					session->state != _network_session_state_host_transition)
					network_session_disband_member(session, index);
				identity++;
			}
			while (--remaining);
		}
	}
	network_session_cancel_reservations(client->session, id);
	// The session record stores the summary as bytes.
	s_session_summary *published = (s_session_summary *)session_get_roster_summary(client->session);
	if (published)
	{
		s_session_summary summary = *published;
		if (summary.remove_party((s_session_id *)id))
			network_session_host_set_summary(client->session, &summary);
	}
}

// Fills in one player's entry in the game roster from the session's record of the player and the address of the
// player's machine. output->machine_user_index holds the local user slot.
// With a playlist (hopper) selected, the levels and rating come from the roster summary if it lists the player.
// Otherwise those assigned in the session stay.
// In a team game an assigned team is clamped to the eight teams. In a game without teams default_team replaces it.
// The caller passes the roster index there, which puts each player on a side of their own. A player without a team
// stays without one. If rules is null, every team stays as it is.
// @retail 0x6e910
void session_player_table_build_entry(const s_network_session_player *player, const s_machine_address *machines,
	const s_game_variant *rules, s_session_summary *summary, char default_team, s_session_player *output,
	long hopper_index)
{
	output->active = true;
	output->has_left_game = false;
	output->machine = machines[player->member_index];
	output->machine_user_index = (short)player->slot;
	output->controller = player->controller_index;
	// The online user ID (XUID) spans user_id and user_flags at the start of the record.
	// The lookup below takes the address of the first field as a long.
	memcpy(&output->id, player, sizeof(output->id));
	// The assigned properties fill the roster entry from name through hopper_rating.
	memcpy(output->name, player->assigned_properties, sizeof(player->assigned_properties));
	if (hopper_index != NONE)
	{
		long summary_index = session_summary_find_player(summary, (long)&player->user_id);
		if (summary_index != NONE)
		{
			output->hopper_index = hopper_index;
			output->hopper_rating = summary->hopper_ratings[summary_index];
			output->hopper_level = (short)summary->hopper_levels[summary_index];
			output->adjusted_level = (short)session_summary_get_adjusted_level(summary, summary_index, hopper_index);
		}
	}
	if (rules && output->team_index != k_no_team_byte)
	{
		if (rules->teams_enabled)
		{
			long team;
			if ((char)output->team_index < 0)
				team = 0;
			else if ((char)output->team_index > k_session_description_maximum_teams - 1)
				team = k_session_description_maximum_teams - 1;
			else
				team = (char)output->team_index;
			output->team_index = (byte)team;
		}
		else
			output->team_index = default_team;
	}
}

// Puts a copy of a join request at the head of the queue, with the address for the answer, and returns true.
// The address argument holds a pointer to an s_network_address_and_port passed as a long.
// Returns false if the queue is full. If allocation fails, the client compacts the network heap and
// tries once more before giving up.
// @retail 0x6dd00
bool c_session_client::session_client_add_request(long address, s_session_join_request *join_request)
{
	bool result = false;
	if (request_count < k_session_client_maximum_requests)
	{
		s_allocator_globals *globals = g_network_heap.allocator;
		s_session_request *request = (s_session_request *)globals->allocator->allocate(sizeof(s_session_request), 0, 0);
		if (!request)
		{
			globals->allocator->compact(0);
			request = (s_session_request *)globals->allocator->allocate(sizeof(s_session_request), 0, 0);
		}
		// The separate tests of request match the original code.
		if (request)
			globals->count++;
		if (request)
		{
			request->join_request = *join_request;
			memcpy(request->sender_address, (const void *)address, sizeof(request->sender_address));
			request->next = requests;
			requests = request;
			request_count++;
			result = true;
		}
	}
	return result;
}

// Frees a join request on the network heap and decreases the allocation count for a nonnull request.
static __forceinline void join_request_release_memory(s_allocator_globals *heap, s_session_request *request)
{
	heap->allocator->release(request, NONE);
	if (request)
		heap->count--;
}

// Takes a request out of the queue and frees it. The caller must pass a non-null request.
// A request that is not in the queue is left alone.
// @retail 0x6ddb0
void session_client_remove_request(c_session_client *client, s_session_request *request)
{
	s_session_request **link = &client->requests;
	while (*link && *link != request)
		link = &(*link)->next;
	if (*link == request)
	{
		*link = (*link)->next;
		// The original also asks for the size of the block and ignores the answer.
		long block_size;
		g_network_heap.allocator->allocator->get_info(request, &block_size);
		join_request_release_memory(g_network_heap.allocator, request);
		client->request_count--;
	}
}

// Returns true if the queue already holds a request from the same machine. The client recognizes it
// by the sending member's identity.
// @retail 0x6de10
bool c_session_client::session_client_has_request_from(s_session_join_request *join_request)
{
	s_session_request *request = requests;
	bool found = false;
	for (; request; request = request->next)
	{
		if (found)
			break;
		if (!memcmp(&request->join_request.member_identity, &join_request->member_identity,
			sizeof(join_request->member_identity)))
			found = true;
	}
	return found;
}

// Gives the session manager its three sessions and what it needs to reach the network: the sender of packets
// outside a channel, the channel observer, the list of sessions and the client that queues join requests.
// The manager starts in the state without a session. Its states enter themselves in the empty table later.
// @retail 0x6de50
void s_session_owner::session_owner_initialize(long out_of_band_sender, long observer, void *session_list,
	c_network_game_session *party_session, c_network_game_session *joining_session,
		c_network_game_session *match_session, void *client)
{
	s_session_owner_view *owner = (s_session_owner_view *)this;
	memset(owner->states, 0, sizeof(owner->states));
	owner->state = _session_manager_state_none;
	owner->out_of_band_sender = out_of_band_sender;
	owner->observer = observer;
	owner->session_list = session_list;
	owner->party_session = party_session;
	owner->joining_session = joining_session;
	owner->match_session = match_session;
	owner->client = client;
	owner->is_updating_state = false;
	owner->is_changing_state = false;
	owner->state_change_pending = false;
}

// Asks the session manager to change to another state (e_session_manager_state) in its next step.
// The request replaces a change that is still pending. session_owner_update skips it if the state is already current.
// state_data is the address, passed as a long, of data_size bytes for the new state. The owner copies them now.
// It has room for sizeof(long) bytes and the size is not checked. The game always passes none.
// @retail 0x6df60
inline void session_owner_request_state(s_session_owner *owner, long manager_state, long data_size, long state_data)
{
	owner->state_change_pending = true;
	owner->requested_state = manager_state;
	owner->data_size = data_size;
	long *data = owner->transition_data;
	*data = 0;
	if (owner->data_size > 0)
		memcpy(data, (const void *)state_data, owner->data_size);
}

// Returns true once every member has the selected map ready or is in the game. Each set bit in the
// optional output mask identifies by index a member that holds up the start.
// @retail 0x6e0f0
inline bool network_session_members_ready(c_network_game_session *session, dword *unready_mask)
{
	dword mask = 0;
	bool ready = true;
	for (long i = 0; i < session->member_count; i++)
	{
		if (session->members[i].properties.map_load_status <= _map_load_status_copying)
		{
			mask |= 1 << i;
			ready = false;
		}
	}
	if (unready_mask)
		*unready_mask = mask;
	return ready;
}

// Registers the joining state with the manager. Entering it later sets the result to pending.
// @retail 0x6f090
void session_state_joining_initialize(c_session_state_joining *joining, s_session_owner *owner)
{
	// The view is a second declaration of the joining state, with the fields of its base class written out.
	s_session_state_joining_view *state = (s_session_state_joining_view *)joining;
	state->owner = (s_session_owner_view *)owner;
	state->index = _session_manager_state_joining;
	state->exits_on_party_loss = true;
	state->skip_cleanup = false;
	state->owner->states[_session_manager_state_joining] = (c_session_state *)joining;
	state->join_result = _session_join_result_failed;
	state->lookup_task_index = NONE;
	state->qos_lookup_index = NONE;
	state->has_target_parameters = false;
	state->needs_target_lookup = false;
	state->can_join_private = false;
	state->is_target_ready = false;
	state->last_target_send_time = 0;
	state->has_started_party_join = false;
	state->has_started_connection = false;
	state->is_cancel_requested = false;
	state->last_cancel_request_time = 0;
}

// Checks whether a machine joining alone can replace its party session with the target.
// A live target has a roster and settings and is ready even if it is about to end.
// A closed target means failure. In any other state the join goes on waiting.
// c_session_state_joining::update makes the target the party session once is_target_ready is set.
// @retail 0x6fc80
void session_state_joining_check_target(c_session_state_joining *self)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)self;
	c_network_game_session *target = state->owner->joining_session;
	// One volatile read supplies the same state to all three tests.
	long session_state = *(volatile long *)&target->state;
	if (session_state != _network_session_state_joining)
	{
		if (session_state != _network_session_state_none)
		{
			if (SESSION_STATE_IS_LIVE(session_state))
				state->is_target_ready = true;
		}
		else
		{
			state->join_result = _session_join_result_failed;
		}
	}
}

// Ends a probe of another machine's connection (quality of service, or QoS). network_qos.h declares it too,
// but its #include stands further down.
void qos_release(long handle);

// Clears the flags and the retry times of a join attempt. The result, the destination, the local users,
// the lookup and probe handles and the times of a party's move stay as they are.
static inline void session_state_joining_reset(s_session_state_joining_view *state)
{
	state->has_target_parameters = false;
	state->needs_target_lookup = false;
	state->can_join_private = false;
	state->is_target_ready = false;
	state->last_target_send_time = 0;
	state->has_started_party_join = false;
	state->has_started_connection = false;
	state->is_cancel_requested = false;
	state->last_cancel_request_time = 0;
}

// Ends the join attempt, releases the lookup and probe and asks to leave joining_session, unless that session
// is closed or this machine is already leaving it. A pending attempt fails. After a successful swap,
// joining_session holds the old party. Otherwise it holds the target.
// @retail 0x6f0f0
void c_session_state_joining::session_state_joining_clean_up()
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)this;
	c_network_game_session *session = state->owner->joining_session;
	if (state->join_result == _session_join_result_pending)
		state->join_result = _session_join_result_failed;
	if (state->lookup_task_index != NONE)
	{
		online_task_close(state->lookup_task_index);
		state->lookup_task_index = NONE;
	}
	if (state->qos_lookup_index != NONE)
	{
		qos_release(state->qos_lookup_index);
		state->qos_lookup_index = NONE;
	}
	if (session->state != _network_session_state_none && !network_session_has_begun_leaving(session))
		network_session_leave(session, false);
	session_state_joining_reset(state);
}

/* Returns a random number between start and end, an adjustment in milliseconds for a matchmaking timer.
   It draws from local_seed, which starts from the clock, and leaves the seed of the simulation alone.
   With the default limits the range is -5536 through 0. */
static inline short session_random_range(short start, short end)
{
	dword *seed = &g_random_seeds->local_seed;
	*seed = *seed * k_random_multiplier + k_random_increment;
	return start + (short)(((end - start) * (*seed >> (long)k_random_result_shift)) >> (long)k_random_result_shift);
}

// Registers the matchmaking state with the manager, with no search, probe or hosting attempt under way and
// none counted. The search and gathering periods get separate random adjustments.
// The search criteria, result counts, buffer sizes and start times are left alone. Matchmaking sets them as it goes.
// @retail 0x70190
void c_session_state_matchmaking::session_state_matchmaking_initialize(s_session_owner *owner)
{
	c_session_state_matchmaking *state = this;
	session_state_initialize((s_session_state_view *)state, (s_session_owner_view *)owner,
		_session_manager_state_matchmaking, true, false);
	// The references keep the order in which the original clears these fields.
	byte &search_active = state->is_search_active;
	search_active = false;
	long &search_results_address = state->search_results;
	search_results_address = 0;
	long &previous_results_address = state->previous_results;
	previous_results_address = 0;
	long &seen_session_ids_address = state->seen_session_ids;
	seen_session_ids_address = 0;
	state->online_query_index = NONE;
	state->quality_probe_index = NONE;
	state->initial_probe_index = NONE;
	state->status = _matchmaking_status_inactive;
	// Both default limits of 60000 ms become -5536 as signed shorts, as in the original.
	state->extra_search_time = session_random_range(0, (short)g_network_configuration.extra_search_time);
	state->extra_gather_time = session_random_range(0, (short)g_network_configuration.extra_gather_time);
	state->is_timing_hosting = false;
	state->hosting_attempt_count = 0;
	state->hosting_success_count = 0;
	state->successful_hosting_time = 0;
	state->is_timing_search = false;
	state->search_attempt_count = 0;
	state->search_success_count = 0;
	state->successful_search_time = 0;
}

// Checks whether this machine may start a join and puts any objection in join_result.
// The manager must be outside a session, before a game or after a game or match.
// If the party session is open, it must be live and this machine must be its leader.
// @retail 0x6f1a0
void c_session_state_joining::session_state_joining_check_allowed()
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)this;
	s_session_owner_view *owner = state->owner;
	long manager_state = owner->state;
	c_network_game_session *session = owner->party_session;
	if (manager_state != _session_manager_state_pre_game && manager_state != _session_manager_state_none &&
		manager_state != _session_manager_state_post_game && manager_state != _session_manager_state_post_match)
		state->join_result = _session_join_result_wrong_state;
	if (state->join_result == _session_join_result_pending)
	{
		if (session->state != _network_session_state_none && !network_session_local_is_leader(session))
			state->join_result = _session_join_result_not_leader;
	}
}

// Requests a join of the session a friend is in, if this machine may start one. Otherwise join_result says why not.
// target points to the friend's XONLINE_FRIEND. The joining state copies it for the later lookup by session ID.
// It also copies the local players' XUIDs from users. There is room for four, but no check of user_count.
// can_join_private allows private slots in a private session.
// @retail 0x6f200
void c_session_state_joining::session_state_joining_begin_by_id(bool can_join_private, const void *target,
	long user_count, const void *users)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)this;
	state->join_result = _session_join_result_pending;
	state->can_join_private = can_join_private;
	session_state_joining_check_allowed();
	if (state->join_result == _session_join_result_pending)
	{
		s_session_owner *owner = (s_session_owner *)state->owner;
		memcpy(state->target, target, sizeof(state->target));
		state->user_count = user_count;
		memset(state->users, 0, sizeof(state->users));
		memcpy(state->users, users, user_count * (long)sizeof(XUID));
		state->needs_target_lookup = true;
		session_owner_request_state(owner, _session_manager_state_joining, 0, 0);
	}
}

// Checks the target's build, network, privacy and slots for local users and records errors in join_result.
// The target's build must be this one or a later one that still accepts it.
// Only the local users count here. A party host requests places for the whole party later.
// If the target is joining, matchmaking, starting a match or playing one, its state takes precedence over
// earlier errors.
// @retail 0x6f2b0
void c_session_state_joining::session_state_joining_check_description(const s_session_description *description, long user_count)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)this;
	// The volatile loads take both build numbers in this order before the protocol test.
	long minimum_version = *(volatile long *)&description->compatible_build;
	long version = *(volatile long *)&description->build;
	if (description->protocol == k_network_session_protocol && version >= k_game_build_number &&
		minimum_version <= k_game_build_number)
	{
		if (description->network_type == (online_logon_connected() ? _network_session_type_online : _network_session_type_system_link))
		{
			short privacy = description->privacy;
			if (privacy == _network_session_privacy_public)
			{
				if (user_count > description->public_open)
					state->join_result = _session_join_result_full;
			}
			else if (privacy == _network_session_privacy_private && state->can_join_private)
			{
				if (user_count > description->private_open)
					state->join_result = _session_join_result_full;
			}
			else
			{
				state->join_result = _session_join_result_closed;
			}
		}
		else
		{
			state->join_result = _session_join_result_other_network;
		}
	}
	else
	{
		state->join_result = _session_join_result_other_version;
	}
	short status = description->state;
	if (status == _session_manager_state_start_match || status == _session_manager_state_in_match ||
		status == _session_manager_state_matchmaking)
		state->join_result = _session_join_result_in_match;
	if (description->state == _session_manager_state_joining)
		state->join_result = _session_join_result_target_joining;
}

// Requests a join of a session that a search has found, if this machine may start a join and the description
// passes its checks. Otherwise join_result says why not. The description supplies the destination without a lookup.
// users points to the XUIDs of the local players who come along. There is room for four, but no check of user_count.
// @retail 0x6f3a0
void c_session_state_joining::session_state_joining_begin_with_description(const s_session_description *description,
	long user_count, const void *users)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)this;
	state->join_result = _session_join_result_pending;
	session_state_joining_check_allowed();
	if (state->join_result == _session_join_result_pending)
		session_state_joining_check_description(description, user_count);
	if (state->join_result == _session_join_result_pending)
	{
		s_session_owner *owner = (s_session_owner *)state->owner;
		state->user_count = user_count;
		memset(state->users, 0, sizeof(state->users));
		memcpy(state->users, users, user_count * (long)sizeof(XUID));
		// A nonzero unlisted also means that the session's key is for local addresses. A host always sends zero.
		state->destination.uses_local_addresses = description->unlisted;
		// The destination stores the network library's ID, key and address in byte arrays.
		*(XNKID *)state->destination.session_id = description->session_id;
		*(XNKEY *)state->destination.session_key = description->key;
		*(XNADDR *)state->destination.host_address = description->host_address;
		state->destination.network_type = description->network_type;
		state->has_target_parameters = true;
		session_owner_request_state(owner, _session_manager_state_joining, 0, 0);
	}
}

// Returns the network time in milliseconds. The clock can be fixed so that a whole network update shares one time.
static inline long session_time_get(void)
{
	long time;
	if (g_network_time_is_fixed)
		time = g_network_time_fixed_value;
	else
		time = GetTickCount();
	return time;
}

// Runs the connection step of a party's move, in which the party host waits for its own link to the target.
// When the target goes live, the host signals the transfer of the other machines and starts its time limit.
// A closed target means failure for the host. The other machines only mark the party join as started.
// @retail 0x6f9d0
void session_state_joining_start_party_transfer(c_session_state_joining *self)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)self;
	c_network_game_session *party = state->owner->party_session;
	c_network_game_session *target = state->owner->joining_session;
	state->has_started_party_join = true;
	if (party->is_session_host())
	{
		long target_state = target->state;
		if (target_state == _network_session_state_none)
		{
			state->join_result = _session_join_result_failed;
		}
		else if (SESSION_STATE_IS_LIVE(target_state))
		{
			network_session_set_mode(party, _network_session_mode_party_join_transfer);
			state->party_transfer_start_time = session_time_get();
		}
	}
}

// Runs the departure step of a party's move, in which each machine switches from the old party to the target session.
// The join fails if the target is no longer live. Otherwise peers can switch immediately.
// The host can switch when it is alone or the time allowed for departure runs out.
// @retail 0x6fbe0
void session_state_joining_check_ready(c_session_state_joining *self)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)self;
	c_network_game_session *party = state->owner->party_session;
	c_network_game_session *target = state->owner->joining_session;
	state->has_started_party_join = true;
	if (session_state_is_live(target))
	{
		if (party->is_session_host())
		{
			long start = state->party_ready_time;
			long now = session_time_get();
			if (party->member_count == 1 || now - start > g_network_configuration.party_departure_time)
				state->is_target_ready = true;
		}
		else
		{
			state->is_target_ready = true;
		}
	}
	else
	{
		state->join_result = _session_join_result_failed;
	}
}

// Requests a return to the lobby to cancel the transfer. The leader changes the mode directly
// if it hosts the party. Otherwise it repeats the request at intervals until the party reaches the lobby.
// @retail 0x6f800
void __stdcall session_state_joining_return_party_to_lobby(c_session_state_joining *self)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)self;
	c_network_game_session *party = state->owner->party_session;
	if (party->session_mode != _network_session_mode_lobby)
	{
		long last_time = state->last_cancel_request_time;
		if (!last_time || session_time_get() - last_time > g_network_configuration.join_cancel_retry_time)
		{
			network_session_parameters_set_mode(party, _network_session_mode_lobby);
			state->last_cancel_request_time = session_time_get();
		}
	}
}

// Sends the leader's destination to the party host and asks it to start reserving places there.
// The leader repeats both requests at intervals until the party is in that mode.
// If it hosts the party itself, they apply at once.
// A missing destination or an attempt to join the party itself fails the join.
// @retail 0x6f880
void __stdcall session_state_joining_send_target(c_session_state_joining *self)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)self;
	c_network_game_session *party = state->owner->party_session;
	if (state->has_target_parameters && network_session_id_differs(party, &state->destination))
	{
		if (party->session_mode != _network_session_mode_party_join_reserve)
		{
			long last_time = state->last_target_send_time;
			if (!last_time || network_clock_elapsed(last_time) > g_network_configuration.join_target_retry_time)
			{
				network_session_parameters_set_join_destination(party, &state->destination);
				network_session_parameters_set_mode(party, _network_session_mode_party_join_reserve);
				state->last_target_send_time = session_time_get();
			}
		}
	}
	else
	{
		state->join_result = _session_join_result_failed;
	}
}

/* Sets how many machines the session can hold and returns true if this machine hosts a live session.
   The change advances the version of the settings sent to peers. */
static inline bool session_set_machine_limit(c_network_game_session *session, long machine_count)
{
	bool result = false;
	if (SESSION_STATE_IS_LIVE(session->state))
	{
		if (session->is_session_host())
		{
			session->max_member_count = machine_count;
			session->parameters_version++;
			result = true;
		}
	}
	return result;
}

// Makes sure that the session has a roster for its next game. Returns true only in _network_session_state_hosting.
// A host that is disbanding or changing hosts gets false and builds no roster. An existing roster stays.
// A new roster includes member addresses and players with assigned controllers. If a difficulty
// is selected, the host then limits the session to two players on one machine without trimming the roster.
// @retail 0x6e720
bool network_session_build_game_roster(c_network_game_session *session)
{
	bool result = false;
	if (session->state == _network_session_state_hosting)
	{
		const s_game_roster_machines *stored_machines = NULL;
		const s_game_roster_players *stored_players = NULL;
		if (session->has_game_roster)
		{
			stored_machines = &session->game_machines;
			stored_players = &session->game_players;
		}

		if (!stored_machines || !stored_players)
		{
			const s_game_variant *rules = (const s_game_variant *)session->multiplayer_rules;
			s_session_summary *summary = (s_session_summary *)session_get_roster_summary(session);
			s_game_roster_machines machines;
			s_session_player players[MAXIMUM_PLAYERS_PER_SESSION];
			memset(&machines, 0, sizeof(machines));
			memset(players, 0, sizeof(players));

			// In s_game_roster_machines, data[0] is machine_mask and data[1] starts the machines array.
			// The access through data matches the original's code.
			long member_count = session->member_count;
			machines.data[0] = (1 << member_count) - 1;
			s_machine_address *addresses = (s_machine_address *)&machines.data[1];
			for (long member_index = 0; member_index < member_count; member_index++)
				addresses[member_index] = session->members[member_index].identity.machine;

			for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
			{
				// Player slots can have gaps. The two copies match the original code.
				dword player_mask;
				memcpy(&player_mask, &session->player_mask, sizeof(player_mask));
				long hopper_index;
				memcpy(&hopper_index, &session->hopper_index, sizeof(hopper_index));
				if ((player_mask & (1 << i)) && session->players[i].controller_index != NONE)
					session_player_table_build_entry(&session->players[i], addresses,
						rules, summary, (char)i, &players[i], hopper_index);
			}

			// The entire player array forms the players member of s_game_roster_players.
			session->set_game_roster(&machines, (s_game_roster_players *)players);
			if (session_state_is_live(session) && session->selected_difficulty != NONE)
			{
				session->set_max_player_count(k_console_campaign_player_limit);
				session_set_machine_limit(session, k_console_campaign_machine_limit);
			}
		}
		result = true;
	}
	return result;
}

// Returns true if the screen shows this dialog. Only the choice and OK screens can be read as a dialog,
// so the screen ID is checked before the dialog ID.
static inline bool session_dialog_is(c_ui_screen *screen, long dialog_id)
{
	bool result = false;
	if (screen && screen->screen_id >= k_choice_dialog_screen_id &&
		(screen->screen_id <= k_ok_dialog_screen_id || screen->screen_id == k_choice_dialog_other_screen_id))
		if (((c_dialog_screen *)screen)->dialog_id == dialog_id)
			result = true;
	return result;
}

/* Every controller can answer a connection loss dialog in the shared window. */
#define k_dialog_all_controllers ((word)-1)

// Ends the online logon, closes both sessions and all windows on connection loss and shows a dialog.
// Any controller can answer it. In a running solo campaign, the answer quits the game. Otherwise the choices are
// the dashboard's network settings or signing out every local player, which leads to the main menu.
// @retail 0x6d270
void online_connection_lost_leave_sessions(void)
{
	window_manager_sign_out();
	window_manager_reset_all_windows();
	long dialog_id = _dialog_online_connection_lost;
	dialog_choice_callback accept = dialog_callback_dashboard_network_configuration;
	bool has_choice = true;
	if (g_current_game && g_current_game->is_running && g_current_game->game_mode == _game_mode_campaign_level &&
		!g_current_game->is_cooperative)
	{
		has_choice = false;
		dialog_id = _dialog_connection_lost_in_campaign;
		accept = pause_game_quit_confirmed;
	}
	bool is_shown = session_dialog_is(g_window_manager.dialog_windows[k_window_channel_shared_window].current, dialog_id);
	if (!session_dialog_is(g_window_manager.dialog_windows[k_window_channel_shared_window].next, dialog_id) && !is_shown)
	{
		if (has_choice)
			dialog_choice_show(_window_channel_dialog, dialog_id, k_window_channel_shared_window, k_dialog_all_controllers, accept,
				dialog_callback_sign_out_to_main_menu, 0);
		else
			dialog_ok_show(_window_channel_dialog, dialog_id, k_window_channel_shared_window, k_dialog_all_controllers, accept, 0);
	}
	// window_manager_sign_out has already closed both sessions. The original tests them once more.
	c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
	if (session->state != _network_session_state_none)
	{
		network_session_end_round_early(session);
		network_session_close(session);
	}
	session = (c_network_game_session *)g_session_lifecycle_state.match_session;
	if (session->state != _network_session_state_none)
	{
		network_session_end_round_early(session);
		network_session_close(session);
	}
}

// Answers and removes every waiting join request. A nonzero reason (e_join_refusal) rejects them all.
// With zero, the session evaluates each request separately.
// @retail 0x6dc60 standard
void __stdcall session_client_answer_all_requests(c_session_client *client, long reason)
{
	s_session_request *request = client->requests;
	while (request)
	{
		s_session_request *next = request->next;
		long rejection = reason;
		if (!rejection)
			rejection = network_session_evaluate_join_request(client->session, &request->join_request);
		network_session_reply_join_request(client->session, (long)request->sender_address,
			&request->join_request, rejection);
		session_client_remove_request(client, request);
		request = next;
	}
}

// Reacts to the loss of the network link. It follows the online sign-out path when a logon task exists.
// Otherwise, during a system link multiplayer game, it closes the party and match and shows a separate
// warning that every controller can answer. At any other time nothing happens.
// @retail 0x6cad0
void __stdcall network_sessions_on_link_lost(long unused)
{
	// Taking its address keeps the unused argument on the stack, as in the original.
	long const *unused_reference = &unused;
	if (g_online_logon_task_index != NONE)
		online_connection_lost_leave_sessions();
	else
	{
		long lobby_mode = session_lobby_get_mode();
		if ((lobby_mode == _lobby_mode_system_link_campaign || lobby_mode == _lobby_mode_system_link_custom_game) &&
			g_current_game && g_current_game->is_running && g_current_game->game_mode == _game_mode_multiplayer)
		{
			c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
			if (session->state != _network_session_state_none)
			{
				network_session_end_round_early(session);
				network_session_close(session);
			}
			session = (c_network_game_session *)g_session_lifecycle_state.match_session;
			if (session->state != _network_session_state_none)
			{
				network_session_end_round_early(session);
				network_session_close(session);
			}
			dialog_ok_show(_window_channel_dialog, _dialog_network_session_lost, k_window_channel_shared_window, k_dialog_all_controllers, 0, 0);
		}
	}
}

// For the lookup and the probe of a friend's session.
#include "session_search_results.h"
#include "network_qos.h"

// Asks the online service for the listed session with this ID. Returns the index of the task, or NONE.
// The definition is in online_session_search.cpp.
long online_match_session_find(XNKID const *session_id);

// Reads the host's session description and returns true if it passes validation and fits in the probe reply.
PRIVATE __forceinline bool qos_result_decode_description(const s_qos_result *qos, s_session_description *out)
{
	return session_description_decode_buffer(qos->data_size, qos->data, out);
}

// Finds the session a friend is in, in three steps over several updates. Each call works on one step.
// The first step starts an online lookup of the friend's session ID. The second waits for the lookup, which
// supplies the host address, and starts a probe of the host. The third waits for the probe, which supplies the
// description used to check compatibility and count open slots. The destination is then ready for the join.
// The code tests for a running lookup or probe first, so the first step stands last.
// If polling reports a failed or missing task, the join stays pending for another try.
// Failure to start the lookup and other failures set join_result.
// @retail 0x6f4b0
void session_state_joining_update_lookup(c_session_state_joining *self)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)self;
	if (state->is_cancel_requested)
	{
		state->join_result = _session_join_result_canceled;
		return;
	}

	// The second step waits for the online service to find the session before asking its host.
	if (state->lookup_task_index != NONE)
	{
		switch (online_task_poll(state->lookup_task_index))
		{
		case _online_task_started:
			goto finish_lookup_update;
		case _online_task_has_first_results:
			return;
		case _online_task_finished:
			{
				s_online_match_session_info result;
				if (online_match_get_found_session(state->lookup_task_index, &result))
				{
					s_qos_target target;
					target.session_id = result.session_id;
					target.key = result.key;
					target.address = result.address;
					state->qos_lookup_index = qos_lookup(_qos_lookup_default_probes, 1,
						g_network_configuration.join_probe_bandwidth, &target);
					if (state->qos_lookup_index == NONE)
						state->join_result = _session_join_result_no_probe;
				}
				else
					state->join_result = _session_join_result_not_found;
			}
			break;
		default:
			// A failed or missing task leaves the join pending. The next update starts another lookup.
			break;
		}
		online_task_close(state->lookup_task_index);
		state->lookup_task_index = NONE;
	}

	// The third step waits for the probe to finish and checks the host's reply.
	else if (state->qos_lookup_index != NONE)
	{
		if (!qos_is_complete(state->qos_lookup_index))
			return;
		s_qos_result result;
		if (qos_target_result(state->qos_lookup_index, 0, &result))
		{
			s_session_description buffer;
			s_session_description *description = &buffer;
			if (qos_result_decode_description(&result, description))
			{
				self->session_state_joining_check_description(description, state->user_count);
				state->needs_target_lookup = false;
				state->can_join_private = false;
				if (state->join_result == _session_join_result_pending)
				{
					state->destination.network_type = description->network_type;
					state->destination.uses_local_addresses = description->unlisted;
					*(XNKID *)state->destination.session_id = description->session_id;
					*(XNKEY *)state->destination.session_key = description->key;
					*(XNADDR *)state->destination.host_address = description->host_address;
					state->has_target_parameters = true;
				}
			}
			else
				state->join_result = _session_join_result_bad_reply;
		}
		else
			state->join_result = _session_join_result_no_reply;
		qos_release(state->qos_lookup_index);
		state->qos_lookup_index = NONE;
	}

	// The first step uses the session ID in the saved copy of the friend's record.
	else
	{
		state->lookup_task_index = online_match_session_find(&((const XONLINE_FRIEND *)state->target)->sessionID);
		if (state->lookup_task_index == NONE)
			state->join_result = _session_join_result_failed;
	}
finish_lookup_update:
	return;
}

// Starts this machine's join of the destination and returns true if joining_session is on its way there.
// Success here does not confirm this machine's admission. Closes any previous joining session first.
// all_players selects the whole party or the saved local players. reserve asks the target to hold their places.
// If the join cannot start, it counts as failed and the host of a live party returns the party to the lobby.
// @retail 0x6fe90 standard
bool __stdcall session_state_joining_connect(c_session_state_joining *state, bool all_players, bool reserve)
{
	c_network_game_session *party = state->owner->party_session;
	c_network_game_session *joining_session = state->owner->joining_session;
	long count = 0;
	network_session_close(joining_session);
	// Each row holds the first two fields of a session player, user_id and user_flags, as one XUID.
	__declspec(align(8)) dword identities[MAXIMUM_PLAYERS_PER_SESSION][sizeof(XUID) / sizeof(dword)];
	memset(identities, 0, sizeof(identities));
	if (all_players)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
			if (party->player_mask & (1 << i))
			{
				memcpy(identities[count], &party->players[i], sizeof(XUID));
				count++;
			}
	}
	else
	{
		// The users and the destination come through the view, a second declaration of the joining state.
		count = ((s_session_state_joining_view *)state)->user_count;
		// The original keeps the copy size on its stack.
		const long &bytes = count * (long)sizeof(XUID);
		memcpy(identities, ((s_session_state_joining_view *)state)->users, bytes);
	}
	// This request sends NONE for playlist levels and ratings and zero for the party session ID.
	long levels[MAXIMUM_PLAYERS_PER_SESSION];
	long ratings[MAXIMUM_PLAYERS_PER_SESSION];
	for (long j = 0; j < MAXIMUM_PLAYERS_PER_SESSION; j++)
	{
		levels[j] = NONE;
		ratings[j] = NONE;
	}
	s_session_id party_session_id;
	memset(&party_session_id, 0, sizeof(party_session_id));
	// The join reads the ID, key and address from the destination's three byte arrays.
	if (network_session_join(joining_session, ((s_session_state_joining_view *)state)->destination.network_type,
		((s_session_state_joining_view *)state)->destination.uses_local_addresses,
		(const XNKID *)((s_session_state_joining_view *)state)->destination.session_id,
		(const XNKEY *)((s_session_state_joining_view *)state)->destination.session_key,
		(const s_session_member_identity *)((s_session_state_joining_view *)state)->destination.host_address,
		count, (const XUID *)identities, levels, ratings,
		reserve, g_network_configuration.join_reservation_time, &party_session_id, 0))
		return true;
	if (SESSION_STATE_IS_LIVE(party->state))
	{
		if (party->is_session_host())
			network_session_set_mode(party, _network_session_mode_lobby);
	}
	state->join_result = _session_join_result_failed;
	return false;
}

// Advances a join by a machine without a party. It requests places for its local players and waits
// for the target to go live. A machine without a destination counts as canceled, as when its party closes
// before it learns where the party is going.
// @retail 0x6fcc0
void session_state_joining_update_alone(c_session_state_joining *self)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)self;
	if (state->is_cancel_requested)
		state->join_result = _session_join_result_canceled;
	else if (!state->has_target_parameters)
		state->join_result = _session_join_result_canceled;
	else
	{
		if (!state->has_started_connection)
		{
			if (session_state_joining_connect(self, false, true))
				state->has_started_connection = true;
		}
		if (state->has_started_connection)
			session_state_joining_check_target(self);
	}
}

// Runs the reservation step of a party's move, in which the party host asks the leader's destination to hold places
// for all party players before the other machines connect. Starting the request moves the party to the connection
// step. A missing destination fails the join. The other machines only mark the party join as started.
// @retail 0x6f940
void session_state_joining_reserve_for_party(c_session_state_joining *self)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)self;
	c_network_game_session *party = state->owner->party_session;
	state->has_started_party_join = true;
	long party_state = party->state;
	if (SESSION_STATE_IS_HOSTING(party_state))
	{
		if (session_state_is_live(party) && party->has_join_destination)
		{
			memcpy(&state->destination, &party->join_destination, sizeof(state->destination));
			state->has_target_parameters = true;
			if (session_state_joining_connect(self, true, true))
				network_session_set_mode(party, _network_session_mode_party_join_connect);
		}
		else
			state->join_result = _session_join_result_failed;
	}
	else
	{
		// The original keeps this unused stack copy when the host test fails.
		volatile long unused = party_state;
	}
}

// Runs the transfer step of a party's move, in which the other machines join the target session.
// Each peer joins with its own local players. The host starts departure once everyone arrives. It fails the join
// if the target stops being live or the timeout expires with players still missing.
// @retail 0x6fa60
void session_state_joining_transfer_party(c_session_state_joining *self)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)self;
	c_network_game_session *party = state->owner->party_session;
	c_network_game_session *target = state->owner->joining_session;
	state->has_started_party_join = true;
	if (party->session_mode == _network_session_mode_party_join_transfer)
	{
		if (party->is_session_host())
		{
			if (session_state_is_live(target))
			{
				if (network_session_all_players_in_other_session(party, target))
				{
					network_session_set_mode(party, _network_session_mode_party_join_departure);
					state->party_ready_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
				}
				else if (network_clock_elapsed(state->party_transfer_start_time) > g_network_configuration.party_transfer_time)
					state->join_result = _session_join_result_failed;
			}
			else
				state->join_result = _session_join_result_failed;
		}
		else
		{
			if (target->state == _network_session_state_none && session_state_is_live(party) &&
				network_session_get_join_destination(party, &state->destination))
			{
				long local_member_index = party->local_member_index;
				state->user_count = 0;
				long i = 0;
				do
				{
					if ((party->player_mask & (1 << i)) && party->players[i].member_index == local_member_index)
					{
						// The XUID includes the flags that follow user_id.
						memcpy(state->users + state->user_count * (long)sizeof(XUID), &party->players[i], sizeof(XUID));
						state->user_count++;
					}
					i++;
				} while (i < MAXIMUM_PLAYERS_PER_SESSION);
				state->has_target_parameters = true;
				// The party host already requested places for the players on the roster at the time.
				session_state_joining_connect(self, false, false);
			}
		}
	}
}

// Advances a join by a whole party, on each of its machines. The leader first sends the destination to the host.
// From then on the party's mode tells how far the move is: reservations, connection, player transfer and departure.
// Only the leader can ask the party to cancel a transfer in progress.
// @retail 0x6f700
void session_state_joining_update_with_party(c_session_state_joining *self)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)self;
	bool is_canceled = state->is_cancel_requested;
	c_network_game_session *party = state->owner->party_session;
	// Cancellation finishes in the lobby and requires leadership of a live party.
	if (is_canceled)
	{
		bool is_leader = false;
		if (session_state_is_live(party))
			is_leader = party->local_member_index == party->leader_index;
		if (is_leader)
		{
			if (party->session_mode == _network_session_mode_lobby)
				state->join_result = _session_join_result_canceled;
			else
				session_state_joining_return_party_to_lobby(self);
		}
		else
			goto failed;
	}
	else
	{
		switch (party->session_mode)
		{
		case _network_session_mode_party_join_reserve:
			session_state_joining_reserve_for_party(self);
			return;
		case _network_session_mode_party_join_connect:
			session_state_joining_start_party_transfer(self);
			return;
		case _network_session_mode_party_join_transfer:
			session_state_joining_transfer_party(self);
			return;
		case _network_session_mode_party_join_departure:
			session_state_joining_check_ready(self);
			return;
		}
		// For other members, a return to the lobby means cancellation.
		bool is_leader = false;
		if (session_state_is_live(party))
			is_leader = party->local_member_index == party->leader_index;
		if (!is_leader)
		{
			state->join_result = party->session_mode == _network_session_mode_lobby ?
				_session_join_result_canceled : _session_join_result_failed;
			return;
		}
		// The leader can resend the destination until reservations begin.
		if (!state->has_started_party_join)
		{
			session_state_joining_send_target(self);
			return;
		}
		// The move had begun, but the party is no longer in any of its steps. A cancellation also ends here
		// if this machine does not lead a live party.
failed:
		state->join_result = _session_join_result_failed;
	}
}
