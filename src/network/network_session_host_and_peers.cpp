// @flags /O2 /Gr /arch:SSE
/* Runs a session, a party or a match of up to 16 machines, from hosting or joining it to closing it.
   The host keeps the roster and settings in sync as machines join and leave. The leader chooses what to play.
   Peers send requests to the host and synchronize their clocks with it.
   The host can hand the session to a successor. If it disappears, the peers can elect one.

   Start at network_session_run_state, at the end. It advances the session by one tick. The rest runs roughly from
   the roster and the session key to leaving, the requests to change settings (network_session_parameters_... for the
   leader, network_session_host_... for the host), the handlers for incoming messages (network_session_handle_...),
   hosting and joining, the search for a new host and the updates that the host sends.

   A member is one machine of the session, a peer a member that is not the host. The observer
   (session_channel_observer.h) opens the channels, one to each remote machine, and watches them.
   A message normally goes in the stream of its member's channel. One sent out of band goes outside that stream,
   straight to the address, and can go before the connection is established.
   A connection_index is the slot of the link connection that a message came in on. network_observer_find_channel
   turns it into the channel_index of this session's channel there, or NONE.
   An open session has any state except none. A live session has a roster and settings. A session stays live while
   a peer leaves it and while its host disbands it or hands it over. It is not live while this machine is joining,
   canceling a join, taking part in an election or disconnected.

   The names of functions and messages call the roster the membership and the settings the parameters.
   Two other lists belong to the settings. The roster summary names the parties and players expected in a match,
   the game roster the machines and players that a game starts with.
   membership_version numbers the roster, parameters_version the settings. A change to either normally advances its
   number. Each is also the first field of a larger record. A copy or memset at its address covers the whole roster
   (s_network_session_membership) or all the settings (s_session_parameters_snapshot). The same holds for
   baseline_membership_version and baseline_parameters_version.
   A baseline is the copy that the host saved at its last update. When the host sends an update, it sends
   only the changes if the peer's recorded version matches a valid baseline. Otherwise it sends a full copy.

   Each member reports which machines it can reach: itself and those with an established channel and a valid
   probe result. The host uses these reports to choose a successor in network_session_update_host_handoff.
   session_id_low and session_id_high hold the two halves of the session ID. A cast of the first to
   s_session_id or XNKID takes both. The key is stored as XNKEY bytes, and each machine's identity holds its
   network address (XNADDR). */

#include "session_parameters_update.h"
#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <time.h>
#include "layout_checks.h"
#include "online_tasks.h"
#include "game_variant_validation.h"
#include "globals.h"
#include "language.h"
#include "network_session_records.h"
#include "network_membership_update.h"
#include "session_channel_observer.h"
#include "network_message_types.h"
#include "session_states.h"
#include "network_configuration_records.h"
#include "network_session_host_and_peers.h"
#include "network_session_messages.h"
#include "matchmaking_hopper.h"
#include "online_round_state.h"
#include "network_session_membership.h"
#include "network_session_reservation_find.h"
#include "xnet_key_registry.h"
#include "out_of_band_packets.h"
#include "network_session_channel.h"
#include "network_session_leave_query.h"
#include "network_session_codecs.h"
#include "transport_random.h"
#include "session_message_dispatch.h"
#include "network_session_host_choice.h"
#include "party_and_match_sessions.h"
#include "network_lifecycle.h"
#include "join_request_sender.h"
#include "port_differences.h"

// Placeholder until the host chooses a seed for the game.
#define k_session_initial_random_seed 0xdeadbeef

enum
{
	k_joining_host_index = 0,           // the initial roster of a joining machine lists only the host
	k_joining_local_index = 1,          // and the machine itself
	k_join_channel_time_unset = 0,
	k_countdown_stopped = 0,            // seconds
	k_election_early_resend_time = 500  // milliseconds
};

// Receives the join requests, departures and closing of a session and decides whether a player may join.
// Only the match has a listener, c_session_client in session_states.h. The session passes pointers
// for the sender and player ID where the client takes their addresses as longs.
class c_network_session_listener
{
public:
	virtual void session_client_receive_join_request(
		const s_network_address_and_port *address, const s_session_join_request *request);
	virtual void session_client_member_left(const s_session_id *id);
	virtual void session_client_session_closed();
	virtual bool session_client_player_may_join(const XUID *identity);
};

// The first registers a session key and is defined in xnet_key_registry.cpp. The second turns a sender's address
// into the network address of its machine and is defined in network_session_codecs.cpp.
bool transport_security_register_key(long index, long uses_local_addresses, bool host,
	const XNKID *kid, const XNKEY *key);
bool transport_security_resolve_address(const s_network_address_and_port *address,
	long uses_local_addresses, long *index_out, XNKID *kid_out, XNKEY *key_out, XNADDR *xnaddr_out);

// Asks the observer to maintain existing channels that are still open.
// Peers wait for the roster and stop when leaving. Joining and established peers
// skip members whose properties are not yet valid.
// @retail 0x62240
void network_session_request_member_channels(c_network_game_session *session)
{
	if (session->state != _network_session_state_none)
	{
		for (long i = 0; i < session->member_count; i++)
		{
			s_network_session_member_state *member = &session->member_states[i];
			if (member->has_channel)
			{
				long state = session->state;
				if (state != _network_session_state_hosting && state != _network_session_state_disbanding &&
					state != _network_session_state_host_handoff && state != _network_session_state_host_transition)
				{
					// The original saves the state on the stack when the host test fails.
					volatile long non_host_state = state;
					if (network_session_has_begun_leaving(session) || session->membership_version == NONE)
						continue;
					if ((SESSION_STATE_IS_LIVE(state) || state == _network_session_state_joining) &&
						!session->members[i].properties_valid)
						continue;
				}
				long channel = member->channel_index;
				if (session->observer->channels[channel].state != _network_observer_channel_state_closed)
					network_observer_request_channel(session->observer, channel);
			}
		}
	}
}

/* How a message goes to a member. */
enum e_session_send_route
{
	_send_on_channel,       /* in the channel's stream */
	_send_to_address,       /* out of band */
	_send_both_ways         /* to the address, and on the channel if it is established */
};

// Returns the current network time in milliseconds. When the clock is fixed, it returns the fixed value.
static inline long network_session_time_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

// Returns the member index for this channel, or NONE if the channel is NONE or no member uses it.
// Some callers use this inline copy of network_session_find_member_by_channel to match the original's code.
static inline long network_session_find_member_by_channel_inline(c_network_game_session *session, long channel_index)
{
	long result = NONE;

	if (channel_index != NONE)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if (session->member_states[i].is_initialized && session->member_states[i].channel_index == channel_index)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Returns the roster index of the machine with this identity, or NONE. The comparison covers the entire
// identity, including the machine's current network address.
// @retail 0x5f760
long network_session_find_member(c_network_game_session *session, const s_session_member_identity *identity)
{
	long result = NONE;

	if (session->state != _network_session_state_none && session->membership_version != NONE)
	{
		for (long i = 0; i < session->member_count; i++)
		{
			if (memcmp(identity, &session->members[i].identity, sizeof(*identity)) == 0)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Returns the roster index of the machine with this six-byte address, or NONE. The machine address alone
// can match a returning member whose full identity has changed.
// @retail 0x5f6f0
long network_session_find_member_by_machine(c_network_game_session *session, const s_machine_address *address)
{
	long result = NONE;

	if (session->state != _network_session_state_none && session->membership_version != NONE)
	{
		for (long i = 0; i < session->member_count; i++)
		{
			s_machine_address machine = session->members[i].identity.machine;
			if (memcmp(&machine, address, sizeof(machine)) == 0)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Returns the player index for this online user ID (XUID), or NONE.
// The ID spans user_id and user_flags at the start of a session player.
// @retail 0x5f890
long network_session_find_player(c_network_game_session *session, const XUID *identity)
{
	long result = NONE;

	if (session->state != _network_session_state_none && session->membership_version != NONE)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if ((session->player_mask & (1 << i)) && memcmp(identity, &session->players[i], sizeof(*identity)) == 0)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Returns the roster index of the machine with this address, or NONE. The session needs a key,
// even if it uses local addresses.
// @retail 0x5f6a0
long network_session_find_member_by_address(c_network_game_session *session, const s_network_address_and_port *address)
{
	long result = NONE;

	if (session->state != _network_session_state_none && session->has_session_key)
	{
		XNADDR xnaddr;
		if (transport_security_resolve_address(address, session->uses_local_addresses, 0, 0, 0, &xnaddr))
			result = network_session_find_member(session, (const s_session_member_identity *)&xnaddr);
	}
	return result;
}

// Returns true if this connection leads to the host of a live session or of one this machine is joining.
// On the host itself the answer is always false. A joining peer can recognize the host's channel before
// the first roster arrives. During an election the former host no longer counts.
// @retail 0x5f600
bool network_session_connection_is_host(c_network_game_session *session, long connection_index)
{
	bool result = false;

	if (session_state_is_live(session) || session->state == _network_session_state_joining)
	{
		if (!session->is_session_host())
		{
			long channel_index = network_observer_find_channel(
				session->observer, session->owner_index, connection_index);
			long member_index = network_session_find_member_by_channel(session, channel_index);
			if (member_index != NONE && member_index == session->host_member_index)
				result = true;
		}
	}
	return result;
}

// Initializes a member's connection record. Both versions start at NONE, so the host sends the roster and
// the settings in full first. With a channel, the member also owes a reply to any mode change that the host
// still waits for.
// @retail 0x5f900
void network_session_member_state_initialize(c_network_game_session *session,
	long member_index, bool has_channel, long channel_index)
{
	s_network_session_member_state *state = &session->member_states[member_index];
	memset(state, 0, sizeof(*state));
	state->is_initialized = true;
	state->has_channel = has_channel;
	state->channel_index = channel_index;
	state->last_membership_version = NONE;
	state->last_parameters_version = NONE;
	state->needs_reestablishment = false;
	if (has_channel && session->is_awaiting_mode_acks)
		state->owes_mode_ack = true;
	state->join_time = network_session_time_now();
}

// Takes a session out of the set of owners that keep the channel open.
PRIVATE __forceinline void network_observer_channel_remove_owner(s_network_observer_channel *channel, long owner_index)
{
	byte owner_bit = (byte)(1 << owner_index);
	byte owners = channel->owner_mask;
	owner_bit = ~owner_bit;
	channel->owner_mask = owners & owner_bit;
}

/* Reads another flag of the same member state. cursor points to the member's owes_mode_ack. */
#define MEMBER_FLAG_BEFORE_ACK(cursor, field) \
	(*(const bool *)((cursor) - (long)offsetof(s_network_session_member_state, owes_mode_ack) \
		+ (long)offsetof(s_network_session_member_state, field)))

// Clears what this machine keeps about the connection to a member and releases this session's claim on the
// channel. Any other owners of the channel stay in place.
// @retail 0x5f970
void network_session_member_state_dispose(c_network_game_session *session, long member_index)
{
	s_network_session_member_state *state = &session->member_states[member_index];

	if (session_state_is_live(session) && session->is_session_host() && state->has_channel && state->owes_mode_ack)
	{
		// The original scans for another outstanding reply and discards the result.
		// The cursor stays on the acknowledgement byte to match the original's code.
		long i = 0;
		const byte *ack_flag = (const byte *)session->member_states + offsetof(s_network_session_member_state, owes_mode_ack);
		do
		{
			if (i != member_index && MEMBER_FLAG_BEFORE_ACK(ack_flag, is_initialized) &&
				MEMBER_FLAG_BEFORE_ACK(ack_flag, has_channel) && *ack_flag)
				break;
			i++;
			ack_flag += sizeof(s_network_session_member_state);
		} while (i < MAXIMUM_PLAYERS_PER_SESSION);
	}
	if (state->channel_index != NONE)
	{
		network_observer_channel_remove_owner(&session->observer->channels[state->channel_index], session->owner_index);
		state->channel_index = NONE;
	}
	memset(state, 0, sizeof(*state));
	state->channel_index = NONE;
}

#undef MEMBER_FLAG_BEFORE_ACK

// Releases the session key and clears the session ID. If connection quality probes are available,
// the session stops answering them first.
// @retail 0x5fb60
void network_session_release_key(c_network_game_session *session)
{
	if (session->has_session_key)
	{
		if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
			XNetQosListen((XNKID *)&session->session_id_low, 0, 0, 0, XNET_QOS_LISTEN_RELEASE);
		s_xnet_registry_entry *entry = SESSION_KEY_ENTRY(session->key_index);
		if (entry->valid)
		{
			XNetUnregisterKey(&entry->kid);
			entry->valid = false;
		}
		session->observer->owners[session->owner_index].key_index = NONE;
		memset(&session->session_id_low, 0, sizeof(s_session_id));
		memset(session->session_key, 0, sizeof(session->session_key));
		session->uses_local_addresses = NONE;
		session->has_session_key = false;
	}
}

// Stores the session's ID and key and starts answering connection quality probes if available.
// A shared channel can use either session's credentials.
// @retail 0x5fb00
void network_session_set_key(c_network_game_session *session, long uses_local_addresses, const XNKID *kid, const XNKEY *key)
{
	session->has_session_key = true;
	*(XNKID *)&session->session_id_low = *kid;
	*(XNKEY *)session->session_key = *key;
	session->uses_local_addresses = uses_local_addresses;
	network_observer_set_owner_key(session->observer, session->owner_index, session->key_index, session->session_key,
		(const s_session_id *)&session->session_id_low, uses_local_addresses);
	if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
		XNetQosListen((XNKID *)&session->session_id_low, 0, 0, 0, XNET_QOS_LISTEN_ENABLE);
}

// Creates a session ID and key and returns true if it installs them. Local addresses use zeros.
// Releases the old key first. The transport tries registration even if key generation fails.
// @retail 0x5fa30
bool network_session_create_key(c_network_game_session *session, long uses_local_addresses, long network_type)
{
	bool result = false;

	network_session_release_key(session);
	if (transport_security_create_key(uses_local_addresses, session->key_index, network_type == _network_session_type_online))
	{
		s_xnet_registry_entry *entry = SESSION_KEY_ENTRY(session->key_index);
		if (entry->valid)
		{
			XNKID kid = entry->kid;
			XNKEY key = entry->key;
			network_session_set_key(session, uses_local_addresses, &kid, &key);
			result = true;
		}
	}
	return result;
}

// Gives the session the supplied ID and key and returns true on success. The key is registered in this
// session's slot before any channels open. The old key is released even if registration fails.
// @retail 0x5fac0
bool network_session_join_key(c_network_game_session *session, long network_type,
	const XNKID *kid, const XNKEY *key, long uses_local_addresses)
{
	// Taking its address keeps the unused argument on the stack, as in the original.
	const long *network_type_reference = &network_type;
	long unused_network_type = *network_type_reference;
	(void)unused_network_type;
	network_session_release_key(session);
	if (transport_security_register_key(session->key_index, uses_local_addresses, false, kid, key))
	{
		network_session_set_key(session, uses_local_addresses, kid, key);
		return true;
	}
	return false;
}

// Copies at most count - 1 wide characters and always ends the copy with a zero.
// The caller supplies room for count wide characters, including the zero.
static inline void wide_string_copy_bounded(wchar_t *dest, const wchar_t *source, long count)
{
	wcsncpy(dest, source, count - 1);
	dest[count - 1] = 0;
}

// Adds a machine to the roster with four empty player slots and no valid properties.
// The host marks the properties valid when it records them. Peers get that flag from the host's roster.
// A missing party_session_id leaves the party ID zero.
// @retail 0x5fbd0
void network_session_add_member(c_network_game_session *session, long member_index, const s_session_member_identity *identity,
	bool has_channel, long channel_index, const s_session_id *party_session_id)
{
	s_session_member *member = &session->members[member_index];
	session->member_count++;
	memset(member, 0, sizeof(*member));
	wide_string_copy_bounded(member->properties.machine_name, L"", NUMBEROF(member->properties.machine_name));
	wide_string_copy_bounded(member->properties.session_name, L"", NUMBEROF(member->properties.session_name));
	member->properties.map_load_status = _map_load_status_none;
	member->properties.map_load_percent = 0;
	memset(member->player_indices, NONE, sizeof(member->player_indices));
	member->properties.downstream_bandwidth = 0;
	member->properties.estimated_bandwidth = 0;
	member->properties.address_translation_mode = _online_nat_type_unknown;
	// The cast keeps the compiler from reordering the map status and identity stores.
	for (long i = 0; i < k_matchmaking_hopper_count; i++)
		((long *)member->properties.hopper_map_status)[i] = _hopper_map_status_unknown;
	member->properties.online_round_status = _online_round_status_none;
	member->identity = *identity;
	if (party_session_id)
		member->party_session_id = *party_session_id;
	network_session_member_state_initialize(session, member_index, has_channel, channel_index);
}

// Sends a message over a member's channel, directly to its address or both ways.
// All routes require a channel. The last uses both ways only if the channel is established.
// @retail 0x62d20
void network_session_send_to_member(c_network_game_session *session,
	long member_index, long route, long message_type, long message_size, void *message)
{
	s_network_session_member_state *state = &session->member_states[member_index];

	if (state->has_channel)
	{
		if (route == _send_on_channel ||
			route == _send_both_ways &&
				session->observer->channels[state->channel_index].state == _network_observer_channel_state_established)
			network_observer_send_message(session->observer, session->owner_index,
				state->channel_index, false, message_type, message_size, message);
		if (route == _send_to_address || route == _send_both_ways)
			network_observer_send_message(session->observer, session->owner_index,
				state->channel_index, true, message_type, message_size, message);
	}
}

// Sends a message to every member by the same e_session_send_route. Members without a channel get nothing.
// @retail 0x62da0
void network_session_send_to_members(c_network_game_session *session,
	long route, long message_type, long message_size, void *message)
{
	for (long i = 0; i < session->member_count; i++)
		network_session_send_to_member(session, i, route, message_type, message_size, message);
}

// Ends the host's wait for replies to a mode change once no member owes one. Removing a member
// may have cleared the last outstanding reply.
// @retail 0x5a2e0
void network_session_check_mode_acknowledged(c_network_game_session *session)
{
	if (session_state_is_live(session) && session->is_session_host() && session->is_awaiting_mode_acks)
	{
		for (long i = 0; i < session->member_count; i++)
		{
			if (session->member_states[i].owes_mode_ack)
				return;
		}
		session->is_awaiting_mode_acks = false;
	}
}

// Removes a machine and its players from the roster. Later members move down one index,
// and the first remaining member takes over if the leader left.
// @retail 0x5fe20
void network_session_remove_member(c_network_game_session *session, long member_index)
{
	long following = session->member_count - member_index - 1;

	for (short slot = 0; slot < MAXIMUM_PLAYERS_PER_MACHINE; slot++)
	{
		long player_index = session->members[member_index].player_indices[slot];
		if (player_index != NONE)
		{
			network_session_remove_player(session, player_index);
			session->membership_version++;
			session->membership_change_count++;
		}
	}
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if ((session->player_mask & (1 << i)) && session->players[i].member_index > member_index)
			session->players[i].member_index--;
	}
	if (session->leader_index == member_index)
		session->leader_index = 0;
	network_session_member_state_dispose(session, member_index);
	if (following > 0)
	{
		memmove(&session->members[member_index], &session->members[member_index + 1], following * sizeof(s_session_member));
		memmove(&session->member_states[member_index], &session->member_states[member_index + 1],
			following * sizeof(s_network_session_member_state));
		if (session->host_member_index > member_index)
			session->host_member_index--;
		if (session->local_member_index > member_index)
			session->local_member_index--;
		if (session->leader_index > member_index)
			session->leader_index--;
	}
	memset(&session->members[session->member_count - 1], 0, sizeof(s_session_member));
	memset(&session->member_states[session->member_count - 1], 0, sizeof(s_network_session_member_state));
	session->member_count--;
	session->membership_version++;
	session->membership_change_count++;
	network_session_check_mode_acknowledged(session);
}

// Tells a member that it is booted and removes it from the roster. Does nothing while disbanding or changing hosts.
// @retail 0x5fd10
void network_session_boot_member(c_network_game_session *session, long member_index)
{
	long state = session->state;
	if (state != _network_session_state_host_handoff && state != _network_session_state_disbanding &&
		state != _network_session_state_host_transition)
	{
		s_session_id message = { session->session_id_low, session->session_id_high };
		network_session_send_to_member(session, member_index, _send_both_ways,
			_network_message_type_session_boot, sizeof(message), &message);
		network_session_remove_member(session, member_index);
	}
}

// Tries to send a member a disband notice, then removes the member and its players. The session goes on
// for the others. An established peer that gets the notice treats the host as lost and may start an election.
// @retail 0x5fda0
void network_session_disband_member(c_network_game_session *session, long member_index)
{
	s_session_id message = *(s_session_id *)&session->session_id_low;
	network_session_send_to_member(session, member_index, _send_both_ways,
		_network_message_type_session_disband, sizeof(message), &message);
	network_session_remove_member(session, member_index);
}

// Changes the session mode on the host, which records the old mode and waits for every member with a channel
// to confirm the new one.
// @retail 0x5a220
void network_session_set_mode(c_network_game_session *session, long mode)
{
	if (session->session_mode != mode)
	{
		bool waiting = false;
		for (long i = 0; i < session->member_count; i++)
		{
			if (session->member_states[i].has_channel)
			{
				session->member_states[i].owes_mode_ack = true;
				waiting = true;
			}
		}
		session->previous_mode = session->session_mode;
		session->is_awaiting_mode_acks = true;
		session->mode_ack_start_time = network_session_time_now();
		session->session_mode = mode;
		session->mode_change_count++;
		session->mode_start_time = network_session_time_now();
		session->parameters_version++;
		if (!waiting && session->is_awaiting_mode_acks)
			session->is_awaiting_mode_acks = false;
	}
}

// Counts a peer's reply to a mode change and returns true if the reply was still owed. The last reply ends
// the wait. The change count distinguishes a reply to this change from an old reply for the same mode.
// @retail 0x5a340
bool network_session_handle_mode_acknowledge(c_network_game_session *session,
	const s_network_message_mode_acknowledge *message, long connection_index)
{
	long channel_index = network_observer_find_channel(session->observer, session->owner_index, connection_index);
	long member_index = network_session_find_member_by_channel_inline(session, channel_index);
	bool result = false;

	if (member_index != NONE && member_index != session->local_member_index && session->is_awaiting_mode_acks &&
		message->mode_count == session->mode_change_count && message->mode == session->session_mode)
	{
		s_network_session_member_state *state = &session->member_states[member_index];
		if (state->owes_mode_ack)
		{
			bool waiting = false;
			state->owes_mode_ack = false;
			result = true;
			for (long i = 0; i < session->member_count; i++)
			{
				if (session->member_states[i].has_channel && session->member_states[i].owes_mode_ack)
				{
					waiting = true;
					break;
				}
			}
			if (!waiting && session->is_awaiting_mode_acks)
				session->is_awaiting_mode_acks = false;
		}
	}
	return result;
}

void network_session_leave_joining(c_network_game_session *session);
void network_session_begin_leave(c_network_game_session *session);
void network_session_disband(c_network_game_session *session);
void network_session_begin_host_handoff(c_network_game_session *session, bool leave, long peer_index);

// Begins this machine's departure. A peer cancels its join or asks the host to let it leave.
// A host seeks a successor, or disbands the session if immediately is set. A new host that still awaits
// confirmation leaves once the change of host is over. Nothing happens if the session is closed, already
// leaving or closing because of a bad roster (has_membership_error).
// During an election an immediate request only sends a refusal. A normal request calls
// network_session_close, which calls back here to send that refusal before closing.
// A disconnected session closes on a normal request and ignores an immediate one.
// The call from network_session_close stays out of line to match the original's code.
__declspec(noinline)
// @retail 0x5a400 standard
void c_network_game_session::leave(bool immediately)
{
	c_network_game_session *session = this;
	long state = session->state;

	if (state != _network_session_state_none && !network_session_has_begun_leaving(session) && !session->has_membership_error)
	{
		switch (state)
		{
		case _network_session_state_established:
			network_session_begin_leave(session);
			break;
		case _network_session_state_joining:
			network_session_leave_joining(session);
			break;
		case _network_session_state_hosting:
		case _network_session_state_host_handoff:
			if (immediately)
				network_session_disband(session);
			else if (state == _network_session_state_host_handoff)
				session->is_leaving_after_handoff = true;
			else
				network_session_begin_host_handoff(session, true, NONE);
			break;
		case _network_session_state_host_transition:
			session->is_leaving_after_handoff = true;
			break;
		case _network_session_state_election:
			if (immediately)
			{
				s_network_message_election_refuse message;
				memset(&message, 0, sizeof(message));
				message.session_id = *(s_session_id *)&session->session_id_low;
				message.reason = _election_refusal_closed;
				network_session_send_to_members(session, _send_both_ways,
					_network_message_type_election_refuse, sizeof(message), &message);
				break;
			}
			network_session_close(session);
			break;
		case _network_session_state_disconnected:
			if (!immediately)
				network_session_close(session);
			break;
		default:
			__assume(0);
		}
	}
}

// Closes this machine's session at once, after requesting an immediate departure.
// Releases the session's claims on member channels and its key and clears the roster,
// game settings and reservations.
// @retail 0x5a520
void network_session_close(c_network_game_session *session)
{
	if (session->state != _network_session_state_none)
	{
		network_session_leave(session, true);
		if (session->listener)
			session->listener->session_client_session_closed();
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if (session->member_states[i].is_initialized)
				network_session_member_state_dispose(session, i);
		}
		session->local_member_index = NONE;
		session->user_reset_count++;
		memset(session->refused_players, 0, sizeof(session->refused_players));
		session->last_sync_reply_time = NONE;
		session->last_sync_request_time = NONE;
		session->has_clock_offset = false;
		session->is_awaiting_mode_acks = false;
		network_session_release_key(session);
		memset(&session->session_id_low, 0, sizeof(s_session_id));
		session->has_membership_error = false;
		session->host_member_index = NONE;
		memset(&session->membership_version, 0, sizeof(s_network_session_membership));
		session->membership_version = NONE;
		memset(&session->parameters_version, 0, sizeof(s_session_parameters_snapshot));
		session->parameters_version = NONE;
		memset(session->reservations, 0, sizeof(session->reservations));
		session->state = _network_session_state_none;
	}
}

// Returns the session's own ID, or NULL if the session is closed or has no key.
// @retail 0x5a600
s_session_id *network_session_get_id(c_network_game_session *session)
{
	s_session_id *result = 0;

	if (session->state != _network_session_state_none && session->has_session_key)
		result = (s_session_id *)&session->session_id_low;
	return result;
}

// Copies the session's ID, key, registry slot and local address flag and returns true if the session
// is open and has a key. Each output is optional, so callers can also test whether the session has a key.
// @retail 0x5a620
bool network_session_get_key(c_network_game_session *session,
	s_session_id *id, byte *key, long *key_index, long *uses_local_addresses)
{
	bool result = false;

	if (session->state != _network_session_state_none && session->has_session_key)
	{
		if (id)
			*id = *(s_session_id *)&session->session_id_low;
		if (key)
			*(XNKEY *)key = *(XNKEY *)session->session_key;
		if (key_index)
			*key_index = session->key_index;
		if (uses_local_addresses)
			*uses_local_addresses = session->uses_local_addresses;
		result = true;
	}
	return result;
}

// Returns true if a member of the session uses this observer channel.
// @retail 0x5a6a0
bool network_session_channel_has_member(c_network_game_session *session, long channel_index)
{
	return network_session_find_member_by_channel_inline(session, channel_index) != NONE;
}

// Tries to send a peer's message to the host if it has a channel.
static __forceinline void network_session_send_to_host(c_network_game_session *session,
	long message_type, long message_size, void *message)
{
	s_network_session_member_state *state = &session->member_states[session->host_member_index];

	if (state->has_channel)
		network_observer_send_message(session->observer, session->owner_index,
			state->channel_index, false, message_type, message_size, message);
}

// Requests a stop to matchmaking and returns true if the session is live. Any member can ask.
// The host records the request for the party. A peer returns true even if it has no channel to the host.
// @retail 0x5a6e0
bool network_session_request_matchmaking_stop(c_network_game_session *session)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			session->parameters_version++;
			session->is_matchmaking_stop_requested = true;
		}
		else
		{
			s_network_message_parameters_request request;
			memset(&request, 0, sizeof(request));
			request.session_id = *(s_session_id *)&session->session_id_low;
			request.change_stop_request = true;
			request.matchmaking_stop_requested = true;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// Reports this machine's properties and returns true if the session is live.
// The host puts its names, map progress and other properties in the roster itself.
// A peer tries to send them to the host if it has a channel. It returns true either way.
// @retail 0x5a790
bool network_session_set_local_properties(c_network_game_session *session, const s_session_member_properties *properties)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			session->members[session->local_member_index].properties_valid = true;
			session->members[session->local_member_index].properties = *properties;
			session->membership_version++;
			session->membership_change_count++;
		}
		else
		{
			s_network_message_peer_properties message;
			memset(&message, 0, sizeof(message));
			message.session_id = *(s_session_id *)&session->session_id_low;
			memcpy(message.properties, properties, sizeof(message.properties));
			network_session_send_to_host(session, _network_message_type_peer_properties, sizeof(message), &message);
		}
		result = true;
	}
	return result;
}

// Requests a local player slot. Returns true if the live host adds or updates the player
// or a live peer prepares the request, even without a channel or eventual host approval.
// A failed replacement on the host can empty the slot. If the player already holds the slot, the host stores
// the new values without advancing the roster version.
// @retail 0x5a880
bool network_session_player_add(c_network_game_session *session, long slot,
	const XUID *identity, long controller_index, const byte *properties, long voice_flags)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long player_index = network_session_add_local_player(session, session->local_member_index, slot, identity);
			if (player_index != NONE)
			{
				s_network_session_player *player = &session->players[player_index];
				player->controller_index = controller_index;
				memcpy(player->requested_properties, properties, sizeof(player->requested_properties));
				player->voice_flags = voice_flags;
				result = true;
			}
		}
		else
		{
			s_network_message_player_add message;
			memset(&message, 0, sizeof(message));
			message.session_id = *(s_session_id *)&session->session_id_low;
			message.slot = slot;
			// The message holds the XUID as three 32-bit words (e_session_xuid_word).
			message.identity[_xuid_low] = ((const dword *)identity)[_xuid_low];
			message.identity[_xuid_high] = ((const dword *)identity)[_xuid_high];
			message.identity[_xuid_flags] = ((const dword *)identity)[_xuid_flags];
			message.controller_index = controller_index;
			memcpy(message.properties, properties, sizeof(message.properties));
			message.voice_flags = voice_flags;
			network_session_send_to_host(session, _network_message_type_player_add, sizeof(message), &message);
			result = true;
		}
	}
	return result;
}

// Updates a local player's request and returns true if the host updates an occupied slot or a live peer
// prepares the request. A peer returns true even without a channel. The request covers the controller,
// settings and voice flags. The settings assigned by the host stay untouched.
// @retail 0x5a9c0
bool network_session_player_set_properties(c_network_game_session *session,
	const byte *properties, long slot, long volatile controller_index, long voice_flags)
{
	// Volatile keeps the controller index in its argument slot for both paths.
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long player_index = session->members[session->local_member_index].player_indices[slot];
			if (player_index != NONE)
			{
				s_network_session_player *player = &session->players[player_index];
				player->controller_index = controller_index;
				memcpy(player->requested_properties, properties, sizeof(player->requested_properties));
				player->voice_flags = voice_flags;
				session->membership_version++;
				session->membership_change_count++;
				result = true;
			}
		}
		else
		{
			s_network_message_player_properties message;
			memset(&message, 0, sizeof(message));
			s_session_id const *source_id = (s_session_id const *)&session->session_id_low;
			message.session_id = *source_id;
			message.slot = slot;
			message.controller_index = controller_index;
			message.voice_flags = voice_flags;
			memcpy(message.properties, properties, sizeof(message.properties));
			network_session_send_to_host(session, _network_message_type_player_properties, sizeof(message), &message);
			result = true;
		}
	}
	return result;
}

// Requests removal from a local slot and returns true if the host removes a player or a live peer
// prepares the request. A peer can return true with an empty slot or no channel to the host.
// @retail 0x5aae0
bool network_session_player_remove(c_network_game_session *session, long slot)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long player_index = session->members[session->local_member_index].player_indices[slot];
			if (player_index != NONE)
			{
				network_session_remove_player(session, player_index);
				session->membership_version++;
				session->membership_change_count++;
				result = true;
			}
		}
		else
		{
			s_network_message_player_remove message;
			memset(&message, 0, sizeof(message));
			message.session_id = *(s_session_id *)&session->session_id_low;
			message.slot = slot;
			network_session_send_to_host(session, _network_message_type_player_remove, sizeof(message), &message);
			result = true;
		}
	}
	return result;
}

// Requests a transfer of leadership and returns true if this machine leads a live session and names
// another member. The host applies the change directly. A peer tries to send the request if it has
// a channel. The host stays the same.
// @retail 0x5aba0 standard
bool __stdcall network_session_delegate_leader(c_network_game_session *session, const s_session_member_identity *identity)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		// The original reloads the identity pointer from its argument slot for the lookup.
		long member_index = network_session_find_member(session,
			*(const s_session_member_identity *const volatile *)&identity);
		if (member_index != NONE && member_index != session->leader_index)
		{
			if (session->is_session_host())
			{
				session->leader_index = member_index;
				session->membership_version++;
				session->membership_change_count++;
			}
			else
			{
				s_network_message_peer_identity message;
				memset(&message, 0, sizeof(message));
				message.session_id = *(s_session_id *)&session->session_id_low;
				message.identity = *identity;
				network_session_send_to_host(session, _network_message_type_delegate_leader, sizeof(message), &message);
			}
			result = true;
		}
	}
	return result;
}

// Requests a boot and returns true if this machine leads a live session and names another member.
// A missing channel, a host change or disbanding can prevent removal despite a true result.
// @retail 0x5acc0 standard
bool __stdcall network_session_boot_machine(c_network_game_session *session, const s_session_member_identity *identity)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		// The original reloads the identity pointer from its argument slot for the lookup.
		long member_index = network_session_find_member(session,
			*(const s_session_member_identity *const volatile *)&identity);
		if (member_index != NONE && member_index != session->local_member_index)
		{
			if (session->is_session_host())
			{
				network_session_boot_member(session, member_index);
			}
			else
			{
				s_network_message_peer_identity message;
				memset(&message, 0, sizeof(message));
				message.session_id = *(s_session_id *)&session->session_id_low;
				message.identity = *identity;
				network_session_send_to_host(session, _network_message_type_boot_machine, sizeof(message), &message);
			}
			result = true;
		}
	}
	return result;
}

// Requests a boot by member index and returns true if this machine is the host.
// Booting the host disconnects it. A host change or disbanding prevents peer removal even on success.
// @retail 0x5ade0
bool network_session_host_boot_member(c_network_game_session *session, long member_index)
{
	bool handled = false;
	if (session->is_session_host())
	{
		if (session->local_member_index == member_index)
			network_session_disconnect(session, _network_session_disconnect_reason_booted);
		else
			network_session_boot_member(session, member_index);
		handled = true;
	}
	return handled;
}

// Makes this machine the leader without a request from the current one and returns true for a live host.
// @retail 0x5ae50
bool network_session_host_become_leader(c_network_game_session *session)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			if (session->leader_index != session->local_member_index)
			{
				session->leader_index = session->local_member_index;
				session->membership_version++;
				session->membership_change_count++;
			}
			result = true;
		}
	}
	return result;
}

// Requests a successor and returns true only in the hosting state, even if there are no peers.
// The host plans to stay in the session. It considers only the specified peer, or every peer for NONE,
// and hands over only to one that outranks it.
// @retail 0x5aeb0
bool network_session_host_seek_successor(c_network_game_session *session, long peer_index)
{
	bool result = false;

	if (session->state == _network_session_state_hosting)
	{
		network_session_begin_host_handoff(session, false, peer_index);
		result = true;
	}
	return result;
}

// Assigns a player's settings and returns true if a live host makes the assignment.
// The settings stay separate from what the player requested. While disbanding or changing hosts,
// the function returns false and changes nothing.
// @retail 0x5aed0
bool network_session_host_set_player_properties(c_network_game_session *session, long player_index, const byte *properties)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long state = session->state;
			if (state != _network_session_state_host_handoff && state != _network_session_state_disbanding &&
				state != _network_session_state_host_transition)
			{
				memcpy(session->players[player_index].assigned_properties, properties,
					sizeof(session->players[player_index].assigned_properties));
				session->membership_version++;
				session->membership_change_count++;
				result = true;
			}
		}
	}
	return result;
}

// Returns true while the host disbands the session, seeks a successor or waits for peers
// to confirm it as the new host after a handoff or election.
// The outgoing host can plan to stay in the session.
// @retail 0x5af50
bool network_session_is_ending_or_moving(c_network_game_session *session)
{
	long state = session->state;
	if (state == _network_session_state_host_handoff || state == _network_session_state_disbanding ||
		state == _network_session_state_host_transition)
		return true;
	return false;
}

// Returns true if the session is live and adding these machines or players would exceed its limits. Reservations
// do not count here. network_session_players_fit accounts for them.
// @retail 0x5af70
bool network_session_would_exceed_limits(c_network_game_session *session, long peer_count, long player_count)
{
	bool result = false;
	if (session_state_is_live(session))
	{
		if (session->member_count + peer_count > session->max_member_count)
			goto at_capacity;
		if (session->player_count + player_count <= session->max_player_count)
			return false;
	at_capacity:
		result = true;
	}
	return result;
}

#pragma inline_depth(0)
// Returns true if the incoming players fit within the player limit. Unfilled reservations reduce the room
// available. Unless ignore_own_reservations is set, each incoming player with an active reservation adds one
// place, even if the reservation is already filled.
// The call to the reservation lookup stays separate to match the original's code.
// @retail 0x5afc0
bool network_session_players_fit(c_network_game_session *session,
	long player_count, const XUID *identities, bool ignore_own_reservations)
{
	long own_reservation_count = 0;

	if (!ignore_own_reservations)
	{
		for (long i = 0; i < player_count; i++)
		{
			if (network_session_find_reservation(session, &identities[i], NULL))
				own_reservation_count++;
		}
	}

	long pending_count = 0;
	s_network_session_reservation *reservation = session->reservations;
	s_network_session_reservation *end = reservation + MAXIMUM_PLAYERS_PER_SESSION;
	for (; reservation < end; reservation++)
	{
		if (reservation->active && !reservation->joined)
			pending_count++;
	}
	return player_count <= session->max_player_count - session->player_count - pending_count + own_reservation_count;
}
#pragma inline_depth()

// Returns the live session's language, or this machine's own without a live session.
// @retail 0x5b150
long network_session_get_language(c_network_game_session *session)
{
	long result = get_current_language();
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->language;
	return result;
}

// Returns the live session's player limit, or MAXIMUM_PLAYERS_PER_SESSION without a live session.
// @retail 0x5b180
long network_session_get_maximum_players(c_network_game_session *session)
{
	long result = MAXIMUM_PLAYERS_PER_SESSION;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->max_player_count;
	return result;
}

// Copies the party's join destination, the session that all its machines are to join.
// Returns true if this session is live and has a destination.
// @retail 0x5b1a0
bool network_session_get_join_destination(c_network_game_session *session, s_session_join_destination *destination)
{
	bool result = false;
	if (SESSION_STATE_IS_LIVE(session->state) && session->has_join_destination)
	{
		memcpy(destination, &session->join_destination, sizeof(session->join_destination));
		result = true;
	}
	return result;
}

// Starts an empty request to change settings, addressed to this session.
static inline void parameters_request_initialize(c_network_game_session *session,
	s_network_message_parameters_request *request)
{
	memset(request, 0, sizeof(*request));
	request->session_id = *(s_session_id *)&session->session_id_low;
}

// Requests a session mode and returns true if this machine leads a live session.
// For the leader's settings requests below, the host applies the change directly. A peer can return
// true even without a channel. Other members see the change only after the host applies it.
// @retail 0x5b1e0
bool network_session_parameters_set_mode(c_network_game_session *session, long mode)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			network_session_set_mode(session, mode);
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_mode = true;
			request.mode = mode;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// Requests what the party is for (e_party_purpose): its own game, matchmaking or neither.
// Returns true for the leader of a live session. The session mode stays the same.
// @retail 0x5b2c0
bool network_session_parameters_set_party_purpose(c_network_game_session *session, long party_purpose)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->parameters_version++;
			session->party_purpose = party_purpose;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_party_purpose = true;
			request.party_purpose = party_purpose;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// Requests the end of the game and always returns true. The host records the request directly.
// A peer sends it only if it has a channel to the host.
PRIVATE __forceinline bool network_session_request_game_end(c_network_game_session *session)
{
	bool result = true;
	if (session->is_session_host())
	{
		long old_version = session->parameters_version;
		session->is_end_requested = result;
		session->parameters_version = old_version + 1;
	}
	else
	{
		s_network_message_parameters_request request;
		parameters_request_initialize(session, &request);
		request.change_end_request = result;
		request.game_end_requested = result;
		network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
	}
	return result;
}

// Requests the end of the current game and returns true for the leader of a live session.
// @retail 0x5b3a0
bool network_session_parameters_request_end(c_network_game_session *session)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
		result = network_session_request_game_end(session);
	return result;
}

// Requests a matchmaking playlist (hopper) and returns true for the leader of a live session.
// Supply an index from 0 through 15 or NONE to clear the selection.
// @retail 0x5b490
bool network_session_parameters_set_hopper_index(c_network_game_session *session, long hopper_index)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->parameters_version++;
			session->hopper_index = hopper_index;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_hopper = true;
			request.hopper_index = hopper_index;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// Requests that the lobby's matchmaking status be cleared and returns true for the leader of a live session.
// The supplied value is ignored.
// @retail 0x5b570
bool network_session_parameters_clear_lobby_status_code(c_network_game_session *session, long unused_value)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->parameters_version++;
			session->lobby_status_code = _matchmaking_status_none;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_lobby_status = true;
			request.lobby_status = _matchmaking_status_none;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// Requests a new roster summary, the parties and players expected in a match (s_session_summary).
// Returns true for a live session's leader with a valid or null summary. Null clears the summary.
// A peer can succeed without sending. The session's own roster stays the same.
// @retail 0x5b650
bool network_session_parameters_set_summary(c_network_game_session *session, const s_session_summary *summary)
{
	bool result = false;
	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (!summary || session_summary_valid(summary))
		{
			if (session->is_session_host())
			{
				if (!summary)
				{
					session->has_roster_summary = false;
					memset(session->roster_summary, 0, sizeof(session->roster_summary));
				}
				else
				{
					session->has_roster_summary = true;
					memcpy(session->roster_summary, summary, sizeof(session->roster_summary));
				}
				session->parameters_version++;
			}
			else
			{
				s_network_message_parameters_request request;
				parameters_request_initialize(session, &request);
				request.change_summary = true;
				if (summary)
				{
					request.has_summary = true;
					memcpy(request.summary, summary, sizeof(request.summary));
				}
				network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
			}
			result = true;
		}
	}
	return result;
}

// Copies up to size characters, sets the last destination byte to zero and returns the destination.
// Supply at least size destination bytes, with size greater than zero.
// The source must have size readable bytes unless it ends in a zero sooner.
static inline char *string_copy_bounded(char *destination, const char *source, dword size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
	return destination;
}

// Requests a map and returns true for the leader of a live session.
// The campaign ID, map ID and scenario path travel together even if only one changed.
// @retail 0x5b790
bool network_session_parameters_set_map_selection(c_network_game_session *session,
	long campaign_id, long map_id, const char *scenario_path)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->campaign_id = campaign_id;
			session->map_id = map_id;
			string_copy_bounded(session->scenario_path, scenario_path, sizeof(session->scenario_path));
			session->parameters_version++;
			return true;
		}
		s_network_message_parameters_request request;
		parameters_request_initialize(session, &request);
		request.change_map = true;
		request.campaign_id = campaign_id;
		request.map_id = map_id;
		string_copy_bounded(request.scenario_path, scenario_path, sizeof(request.scenario_path));
		network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		result = true;
	}
	return result;
}

// Requests a simulation kind and returns true for the leader of a live session.
// The kind and each machine's role determine its simulation mode.
// @retail 0x5b8e0
bool network_session_parameters_set_simulation_kind(c_network_game_session *session, long simulation_kind)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->parameters_version++;
			session->simulation_kind = simulation_kind;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_simulation_kind = true;
			request.simulation_kind = simulation_kind;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

/* The rules as network_session_parameters_set_game_variant takes them. */
struct s_session_game_variant
{
	s_game_variant rules;
};
CHECK_SIZE(s_session_game_variant, sizeof(s_game_variant));

// Requests multiplayer rules and returns true for the leader of a live session.
// No variant or an inactive engine requests a reset. A peer can succeed without a channel.
// @retail 0x5b9d0
bool network_session_parameters_set_game_variant(c_network_game_session *session, const s_session_game_variant *variant)
{
	s_session_game_variant rules;
	bool result = false;

	if (variant && variant->rules.engine_type != _match_engine_inactive)
		rules = *variant;
	else
		memset(&rules, 0, sizeof(rules));
	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->parameters_version++;
			memcpy(session->multiplayer_rules, &rules, sizeof(rules));
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_game_variant = true;
			memcpy(request.multiplayer_rules, &rules, sizeof(rules));
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// Reports whether the leader is still editing settings and returns true for the leader of a live session.
// @retail 0x5bb20
bool network_session_parameters_set_leader_editing_flags(c_network_game_session *session, const byte *leader_edits)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->leader_is_editing[0] = *leader_edits;
			session->parameters_version++;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_editing_status = true;
			request.leader_is_editing = *leader_edits;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// Requests a campaign difficulty and returns true for the leader of a live session.
// NONE selects multiplayer when the game starts.
// @retail 0x5bc10
bool network_session_parameters_set_campaign_difficulty(c_network_game_session *session, short difficulty)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->parameters_version++;
			session->selected_difficulty = difficulty;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_difficulty = true;
			request.difficulty = difficulty;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// Requests a session language and returns true for the leader of a live session.
// A host that leads can select English (zero), but the host ignores zero from a peer.
// @retail 0x5bd00
bool network_session_parameters_set_language(c_network_game_session *session, long language)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->parameters_version++;
			session->language = language;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_language = true;
			request.language = language;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// Requests a privacy level and returns true for the leader of a live session.
// The host checks this level when a machine asks to join.
// @retail 0x5bde0
bool network_session_parameters_set_privacy(c_network_game_session *session, long privacy)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->parameters_version++;
			session->privacy = privacy;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_privacy = true;
			request.privacy = privacy;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// Applies a countdown request on the host and returns true if it advances the settings version.
// Only a request credited to the leader can start or stop the countdown. Other members can change the seconds,
// apply a delay or clear one.
// The countdown is in seconds. Fewer seconds than at the start of a delay clear that delay first.
// A new delay applies only if the countdown was running and stays running.
// A player delay records the player's XUID. Changing the XUID alone has no effect.
// @retail 0x5df30
bool network_session_set_countdown(c_network_game_session *session, bool start,
	long countdown, long mode, long member_index, const long *delaying_player_id)
{
	bool apply_delay = false;
	bool changed = false;

	if (member_index != session->leader_index)
		start = session->is_countdown_active;
	if (session->countdown_mode != _countdown_delay_none && session->countdown_time_at_delay > countdown)
	{
		session->countdown_mode = _countdown_delay_none;
		session->countdown_time_at_delay = NONE;
		memset(session->delaying_player_id, 0, sizeof(session->delaying_player_id));
		session->parameters_version++;
		changed = true;
	}
	if (mode != _countdown_delay_none && start && session->is_countdown_active)
		apply_delay = true;
	if (session->is_countdown_active != start || session->countdown_time != countdown || session->countdown_mode != mode)
	{
		session->is_countdown_active = start;
		session->countdown_time = countdown;
		if (apply_delay)
		{
			session->countdown_mode = mode;
			session->countdown_time_at_delay = countdown;
			if (mode == _countdown_delay_by_player)
			{
				memcpy(session->delaying_player_id, delaying_player_id, sizeof(session->delaying_player_id));
				session->parameters_version++;
				return true;
			}
		}
		else
		{
			session->countdown_mode = _countdown_delay_none;
			session->countdown_time_at_delay = NONE;
		}
		memset(session->delaying_player_id, 0, sizeof(session->delaying_player_id));
		session->parameters_version++;
		changed = true;
	}
	return changed;
}

// Stops the countdown and returns true if this machine hosts a live session.
// An already stopped countdown also succeeds.
// @retail 0x5bec0
bool network_session_stop_countdown(c_network_game_session *session)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			network_session_set_countdown(session, false, k_countdown_stopped,
				_countdown_delay_none, session->leader_index, 0);
			result = true;
		}
	}
	return result;
}

// Requests a countdown change and returns true if the session is live, even if the request
// never goes out or changes nothing. Supply the player's XUID for a player delay.
// @retail 0x5bf10
bool network_session_request_countdown_change(c_network_game_session *session,
	bool start, long countdown, long mode, const long *delaying_player_id)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			network_session_set_countdown(session, start, countdown, mode, session->local_member_index, delaying_player_id);
		}
		else
		{
			s_network_message_countdown_timer message;
			memset(&message, 0, sizeof(message));
			message.session_id = *(s_session_id *)&session->session_id_low;
			message.start = start;
			message.countdown = countdown;
			message.countdown_mode = mode;
			if (mode == _countdown_delay_by_player)
			{
				message.delaying_player_id[_xuid_low] = delaying_player_id[_xuid_low];
				message.delaying_player_id[_xuid_high] = delaying_player_id[_xuid_high];
				message.delaying_player_id[_xuid_flags] = delaying_player_id[_xuid_flags];
			}
			network_session_send_to_host(session, _network_message_type_countdown_timer, sizeof(message), &message);
		}
		result = true;
	}
	return result;
}

// Returns true if the destination is another session than this one. A closed session or a missing
// destination cannot match and also gives true.
// @retail 0x5c190
bool network_session_id_differs(c_network_game_session *session, const s_session_join_destination *destination)
{
	bool result = true;

	if (session->state != _network_session_state_none && destination)
	{
		if (memcmp(destination->session_id, &session->session_id_low, sizeof(destination->session_id)) == 0)
			result = false;
	}
	return result;
}

// Requests a join destination and returns true if a live session's leader supplies a destination
// for another session or null to clear it. A peer can succeed without a channel.
// @retail 0x5c010
bool network_session_parameters_set_join_destination(c_network_game_session *session,
	const s_session_join_destination *destination)
{
	bool result = false;
	if (session_state_is_live(session))
	{
		if (!destination || network_session_id_differs(session, destination))
		{
			if (network_session_local_is_leader(session))
			{
				if (session->is_session_host())
				{
					if (!destination)
					{
						session->has_join_destination = false;
						memset(&session->join_destination, 0, sizeof(session->join_destination));
					}
					else
					{
						session->has_join_destination = true;
						memcpy(&session->join_destination, destination, sizeof(session->join_destination));
					}
					session->parameters_version++;
				}
				else
				{
					s_network_message_parameters_request request;
					parameters_request_initialize(session, &request);
					request.change_destination = true;
					if (destination)
					{
						request.has_destination = true;
						memcpy(&request.destination, destination, sizeof(request.destination));
					}
					network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
				}
				result = true;
			}
		}
	}
	return result;
}

// Records the online round ID, the key under which the online service registers the game.
// Returns true for a live host. A null ID clears it.
// @retail 0x5c1c0
bool network_session_host_set_round_id(c_network_game_session *session, const s_session_id *id)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			session->has_round_id = id != 0;
			if (session->has_round_id)
			{
				session->round_id_low = id->low;
				session->round_id_high = id->high;
			}
			else
			{
				s_session_id *round_id = (s_session_id *)&session->round_id_low;
				memset(round_id, 0, sizeof(*round_id));
			}
			session->parameters_version++;
			result = true;
		}
	}
	return result;
}

// Clears an earlier request to stop matchmaking and returns true for a live host.
// The host does so when setting up a search.
// @retail 0x5c240
bool network_session_host_clear_matchmaking_stop_request(c_network_game_session *session)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			if (session->is_matchmaking_stop_requested)
			{
				session->is_matchmaking_stop_requested = false;
				session->parameters_version++;
			}
			result = true;
		}
	}
	return result;
}

// Publishes the matchmaking status (e_matchmaking_status) to the lobby and returns true for a live host.
// The settings version advances only when the status changes.
// @retail 0x5c290
bool network_session_host_set_lobby_status_code(c_network_game_session *session, long status)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			if (session->lobby_status_code != status)
			{
				session->lobby_status_code = status;
				session->parameters_version++;
			}
			result = true;
		}
	}
	return result;
}

// Publishes matchmaking progress and returns true for a live host. Its stages are the search, the wait
// for more players, the delay before the start and the wait until every machine has the map ready.
// @retail 0x5c2e0
bool network_session_host_set_matchmaking_progress(c_network_game_session *session,
	const s_matchmaking_progress *progress)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			if (memcmp(progress, &session->matchmaking_progress, sizeof(session->matchmaking_progress)) != 0)
			{
				memcpy(&session->matchmaking_progress, progress, sizeof(session->matchmaking_progress));
				session->parameters_version++;
			}
			result = true;
		}
	}
	return result;
}

// Publishes or clears the roster summary and returns true if a live host receives a valid summary or null.
// A null pointer clears it. Another member can be the leader.
// @retail 0x5c350
bool network_session_host_set_summary(c_network_game_session *session, const s_session_summary *summary)
{
	bool result = false;
	if (session_state_is_live(session) && session->is_session_host())
	{
		if (!summary || session_summary_valid(summary))
		{
			if (!summary)
			{
				session->has_roster_summary = false;
				memset(session->roster_summary, 0, sizeof(session->roster_summary));
			}
			else
			{
				session->has_roster_summary = true;
				memcpy(session->roster_summary, summary, sizeof(session->roster_summary));
			}
			session->parameters_version++;
			result = true;
		}
	}
	return result;
}

// Sets the party's join destination and returns true if a live host names another session or clears
// the destination with a null pointer. Another member can be the leader.
// @retail 0x5c3f0
bool network_session_host_set_join_destination(c_network_game_session *session, const s_session_join_destination *destination)
{
	bool result = false;
	if (session_state_is_live(session) && session->is_session_host())
	{
		if (!destination || network_session_id_differs(session, destination))
		{
			if (!destination)
			{
				session->has_join_destination = false;
				memset(&session->join_destination, 0, sizeof(session->join_destination));
			}
			else
			{
				session->has_join_destination = true;
				memcpy(&session->join_destination, destination, sizeof(session->join_destination));
			}
			session->parameters_version++;
			result = true;
		}
	}
	return result;
}

#pragma inline_depth(0)
// Returns true if the address identifies the remote host while live or joining.
// While joining, the saved host address also suffices, regardless of port.
// The address checks stay separate to match the original's code.
// @retail 0x5f7c0
bool network_session_address_is_host(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;

	if (network_session_address_is_joining_host(session, address))
	{
		result = true;
	}
	else
	{
		long session_state;
		session_state = session->state;
		if (SESSION_STATE_IS_LIVE(session_state) || session_state == _network_session_state_joining)
		{
			long member_index = network_session_find_member_by_address(session, address);
			if (member_index != NONE && (long)member_index != session->local_member_index &&
				member_index == session->host_member_index)
				result = true;
		}
	}
	return result;
}
#pragma inline_depth()

// Asks the host for the session's time to refresh the peer's clock offset. The first request goes at once.
// Later ones wait for the refresh interval since the last reply and the retry interval since the last
// request. Nothing goes out without an established channel to the host or once this machine begins to leave.
// @retail 0x62990
void network_session_send_time_synchronize(c_network_game_session *session)
{
	s_network_session_member_state *member = &session->member_states[session->host_member_index];
	if (session->observer->channels[member->channel_index].state == _network_observer_channel_state_established &&
		!network_session_has_begun_leaving(session))
	{
		long last_reply = session->last_sync_reply_time;
		if (last_reply == NONE || network_session_time_now() - last_reply > g_network_configuration.clock_sync_refresh_time)
		{
			if (session->last_sync_request_time == NONE ||
				network_clock_elapsed(session->last_sync_request_time) > g_network_configuration.clock_sync_retry_time)
			{
				s_network_message_time_synchronize message;
				memset(&message, 0, sizeof(message));
				message.type = _time_synchronize_request;
				message.session_id = *(s_session_id *)&session->session_id_low;
				// The original clears the peer and host timestamp pairs separately.
				memset(message.times, NONE, sizeof(message.times) / 2);
				memset(message.times + (long)_host_receive_time, NONE, sizeof(message.times) / 2);
				network_observer_send_message(session->observer, session->owner_index, member->channel_index, true,
					_network_message_type_time_synchronize, sizeof(message), &message);
				session->last_sync_request_time = network_session_time_now();
			}
		}
	}
}

// Makes this machine an established peer of the host. Forgets the refusals of its players
// and tries to restart clock synchronization.
// @retail 0x612c0
void network_session_enter_state_established(c_network_game_session *session)
{
	long established_time = network_session_time_now();
	session->user_reset_count++;
	memset(session->refused_players, 0, sizeof(session->refused_players));
	memset(&session->last_sync_reply_time, NONE, sizeof(session->last_sync_reply_time));
	memset(&session->last_sync_request_time, NONE, sizeof(session->last_sync_request_time));
	memset(session->state_data, 0, SESSION_STATE_DATA_SIZE);
	session->established_time = established_time;
	session->state = _network_session_state_established;
	network_session_send_time_synchronize(session);
}

// Handles either half of a clock exchange. The host answers a remote member's request unless it is leaving.
// A peer sets its clock offset from the host's reply. Averaging the two offsets cancels the travel time if
// the trip takes as long each way. Returns true if the host tries to queue a reply or the peer sets its offset.
// message_data points to the session ID at the start of the full message.
// @retail 0x5e030
bool __stdcall network_session_handle_time_synchronize(const s_session_id *message_data,
	c_network_game_session *session, const s_network_address_and_port *address)
{
	const s_network_message_time_synchronize *message = (const s_network_message_time_synchronize *)message_data;
	bool result = false;

	if (session_state_is_live(session) || session->state == _network_session_state_joining)
	{
		if (session->is_session_host())
		{
			long member_index = network_session_find_member_by_address(session, address);
			if (member_index != NONE && member_index != session->local_member_index &&
				message->type == _time_synchronize_request && !network_session_has_begun_leaving(session))
			{
				s_network_message_time_synchronize reply = *message;
				reply.type = _time_synchronize_reply;
				network_message_out_of_band_queue(session->out_of_band_sender, (long)address,
					_network_message_type_time_synchronize, sizeof(reply), &reply);
				result = true;
			}
		}
		else if (network_session_address_is_host(session, address) && message->type == _time_synchronize_reply)
		{
			const long &offset_at_request = message->times[_host_receive_time] - message->times[_peer_send_time];
			const long &offset_at_reply = message->times[_host_send_time] - message->times[_peer_receive_time];
			session->clock_offset_milliseconds = (offset_at_request + offset_at_reply) / 2;
			session->has_clock_offset = true;
			session->last_sync_reply_time = network_session_time_now();
			result = true;
		}
	}
	return result;
}

// Returns true if both sessions are live and every player in the first is also in the second.
// The second may have extra players. Each player record starts with the XUID used for the lookup.
// @retail 0x5f810
bool network_session_all_players_in_other_session(c_network_game_session *session, c_network_game_session *other)
{
	bool result = false;
	if (session_state_is_live(other) && session_state_is_live(session))
	{
		result = true;
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if ((session->player_mask & (1 << i)) &&
				network_session_find_player(other, (const XUID *)&session->players[i]) == NONE)
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

// Returns a pointer to the session's record of the join in progress.
static inline s_network_session_joining_data *session_state_joining(c_network_game_session *session)
{
	return &session->joining;
}

// Writes the smaller of two address lengths to shorter.
PRIVATE __forceinline void address_length_minimum(short first, short second, short *shorter)
{
	if (first > second)
		*shorter = second;
	else
		*shorter = first;
}

// Returns true if the nonempty addresses match in length and bytes, ignoring the port.
PRIVATE __forceinline bool transport_addresses_equal(const s_network_address_and_port *first,
	const s_network_address_and_port *second)
{
	short length;
	address_length_minimum(first->address_length, second->address_length, &length);
	return first->address_length > 0 && first->address_length == second->address_length && memcmp(first, second, length) == 0;
}

// Returns true during a join if the address matches the host address saved at the start of the join.
// This test ignores the port and works before the host sends the first roster.
// @retail 0x5c8f0
bool network_session_address_is_joining_host(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;

	if (session->state == _network_session_state_joining)
		result = transport_addresses_equal(address, &session->joining.host_address);
	return result;
}

// Returns true if this machine is canceling a join and the address is that of the host it asked to join.
// The roster is gone by then, so the saved address decides. The port does not matter.
// @retail 0x5c940
bool network_session_address_is_join_abort_host(c_network_game_session *session,
	const s_network_address_and_port *address)
{
	bool result = false;

	if (session->state == _network_session_state_leaving_join)
		result = transport_addresses_equal(address, &session->leaving_join.host_address);
	return result;
}

// Puts a player in a local slot of a member and returns the player's session index, or NONE on refusal.
// The same player in the same slot keeps the existing index. The host refuses a player already
// in another slot. A different player in the requested slot leaves before the host checks
// whether the replacement can join.
// @retail 0x60000
long network_session_add_local_player(c_network_game_session *session, long member_index, long slot, const XUID *identity)
{
	long player_index = session->members[member_index].player_indices[slot];

	if (player_index != NONE)
	{
		if (memcmp(&session->players[player_index], identity, sizeof(*identity)) == 0)
			return player_index;
		network_session_remove_player(session, player_index);
		session->membership_version++;
		session->membership_change_count++;
		player_index = NONE;
	}
	if (network_session_find_player(session, identity) == NONE &&
		(!session->listener || session->listener->session_client_player_may_join(identity)))
	{
		s_network_session_reservation *reservation;
		if (network_session_find_reservation(session, identity, &reservation) ||
			network_session_get_open_slot_count(session) > 0)
		{
			for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
			{
				if (!(session->player_mask & (1 << i)))
				{
					player_index = i;
					break;
				}
			}
			network_session_add_player(session, member_index, identity, player_index, slot);
			session->membership_version++;
			session->membership_change_count++;
		}
	}
	return player_index;
}

void network_session_update_leaving_join(c_network_game_session *session);
void network_session_update_leaving(c_network_game_session *session);

// Cancels a join in progress and checks whether it is time to send the first cancellation.
// This clears the partial membership but keeps the address and nonce for retries.
// The nonce is the random value that identifies this join attempt.
// @retail 0x61180
void network_session_leave_joining(c_network_game_session *session)
{
	s_network_session_leaving_join_data cancellation;

	memset(&cancellation, 0, sizeof(cancellation));
	cancellation.host_identity = session_state_joining(session)->host_identity;
	cancellation.host_address = session_state_joining(session)->host_address;
	cancellation.member_identity = session_state_joining(session)->request.member_identity;
	cancellation.nonce[0] = session_state_joining(session)->request.nonce[0];
	cancellation.nonce[1] = session_state_joining(session)->request.nonce[1];
	cancellation.join_start_time = session_state_joining(session)->start_time;
	cancellation.start_time = network_session_time_now();
	network_session_reset_refusals_and_clock(session);
	memset(&session->parameters_version, 0, sizeof(s_session_parameters_snapshot));
	session->parameters_version = NONE;
	memset(&session->membership_version, 0, sizeof(s_network_session_membership));
	session->membership_version = NONE;
	session->host_member_index = NONE;
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (session->member_states[i].is_initialized)
			network_session_member_state_dispose(session, i);
	}
	memset(&session->local_member_index, NONE, sizeof(session->local_member_index));
	network_session_enter_state_with_data(session, _network_session_state_leaving_join, &cancellation, sizeof(cancellation));
	network_session_update_leaving_join(session);
}

// Starts the departure of an established peer and tries to send its first leave request immediately.
// @retail 0x61330
void network_session_begin_leave(c_network_game_session *session)
{
	s_network_session_leaving_data leaving;

	memset(&leaving, 0, sizeof(leaving));
	leaving.start_time = network_session_time_now();
	leaving.last_request_time = NONE;
	network_session_enter_state_with_data(session, _network_session_state_leaving, &leaving, sizeof(leaving));
	network_session_update_leaving(session);
}

#pragma inline_depth(0)
// Starts disbanding and tries to notify each peer with a channel.
// The host closes its session on the next tick unless it closes sooner.
// Established peers can elect a replacement.
// The send call stays separate to match the original's code.
// @retail 0x61450
void network_session_disband(c_network_game_session *session)
{
	s_session_id message = { session->session_id_low, session->session_id_high };
	network_session_send_to_members(session, _send_both_ways,
		_network_message_type_session_disband, sizeof(message), &message);
	memset(session->state_data, 0, SESSION_STATE_DATA_SIZE);
	session->state = _network_session_state_disbanding;
}
#pragma inline_depth()

// Starts the host's search for a successor. leave tells whether the host goes once another machine has
// taken over or stays as a peer. A peer index of NONE lets the host consider every other member.
// A host with no peers disbands immediately if it wants to leave and otherwise does nothing.
// @retail 0x614a0
void network_session_begin_host_handoff(c_network_game_session *session, bool leave, long peer_index)
{
	if (session->member_count > 1)
	{
		s_network_session_handoff_data handoff;
		memset(&handoff, 0, sizeof(handoff));
		handoff.is_leaving = leave;
		handoff.selected_host_index = NONE;
		handoff.search_start_time = network_session_time_now();
		if (peer_index == NONE)
			handoff.candidate_mask = ((1 << session->member_count) - 1) & ~(1 << session->local_member_index);
		else
			handoff.candidate_mask = 1 << peer_index;
		network_session_enter_state_with_data(session, _network_session_state_host_handoff, &handoff, sizeof(handoff));
	}
	else if (leave)
	{
		network_session_leave(session, true);
	}
}

// Returns the number of milliseconds since the given time on the network clock.
static inline long network_session_time_since(long time)
{
	return network_session_time_now() - time;
}

// Repeats the cancellation of a join at intervals. It goes out of band and can reach the host
// without a working channel.
// @retail 0x623e0
void network_session_update_leaving_join(c_network_game_session *session)
{
	s_network_session_leaving_join_data *cancellation = &session->leaving_join;

	if (network_session_time_since(cancellation->last_send_time) > g_network_configuration.join_abort_retry_time)
	{
		s_network_message_join_abort message;
		memset(&message, 0, sizeof(message));
		message.session_id = *(s_session_id *)&session->session_id_low;
		message.nonce[0] = cancellation->nonce[0];
		message.nonce[1] = cancellation->nonce[1];
		network_message_out_of_band_queue(session->out_of_band_sender, (long)&cancellation->host_address,
			_network_message_type_join_abort, sizeof(message), &message);
		cancellation->last_send_time = network_session_time_now();
	}
}

// Sends the host a leave request, the first at once and later ones at intervals. Each goes out of band and also
// on the host's channel if that is established. Without a channel nothing goes out, but the timer restarts.
// @retail 0x62480
void network_session_update_leaving(c_network_game_session *session)
{
	s_network_session_leaving_data *leaving = &session->leaving;
	long last_request_time = leaving->last_request_time;

	if (last_request_time == NONE ||
		network_session_time_since(last_request_time) > g_network_configuration.leave_request_retry_time)
	{
		s_session_id message = { session->session_id_low, session->session_id_high };
		network_session_send_to_member(session, session->host_member_index, _send_both_ways, _network_message_type_leave_session,
			sizeof(message), &message);
		leaving->last_request_time = network_session_time_now();
	}
}

// Retries a join cancellation when due or closes the session on timeout.
// @retail 0x618d0
void network_session_update_leaving_join_timeout(c_network_game_session *session)
{
	s_network_session_leaving_join_data *cancellation = &session->leaving_join;

	if (network_session_time_since(cancellation->start_time) > g_network_configuration.join_abort_wait_time)
		network_session_close(session);
	else
		network_session_update_leaving_join(session);
}

// Retries a leave request when due or closes the session on timeout.
// @retail 0x61910
void network_session_update_leaving_timeout(c_network_game_session *session)
{
	s_network_session_leaving_data *leaving = &session->leaving;

	if (network_session_time_since(leaving->start_time) > g_network_configuration.leave_request_wait_time)
		network_session_close(session);
	else
		network_session_update_leaving(session);
}

// Returns true if the session state makes this machine the host, including during disbanding or handoff.
static __forceinline bool network_session_state_is_host_local(long state)
{
	bool result = false;
	if (SESSION_STATE_IS_HOSTING(state))
		result = true;
	else
	{
		// The original saves the state on the stack when the host test fails.
		volatile long non_host_state = state;
	}
	return result;
}

// Reacts to the loss of the host. An established peer starts an election if the roster lists at least two
// machines. The lost host counts, so a lone survivor can elect itself. Otherwise the session closes.
// @retail 0x62ab0
void network_session_host_lost(c_network_game_session *session)
{
	long state = session->state;
	switch (state)
	{
	case _network_session_state_leaving_join:
		network_session_close(session);
		return;
	case _network_session_state_established:
		break;
	case _network_session_state_leaving:
		network_session_close(session);
		return;
	case _network_session_state_hosting:
		break;
	case _network_session_state_disbanding:
		network_session_close(session);
		return;
	case _network_session_state_host_handoff:
	case _network_session_state_host_transition:
		if (session->is_leaving_after_handoff)
		{
			network_session_close(session);
			return;
		}
		break;
	}
	if (SESSION_STATE_IS_LIVE(state) && !network_session_state_is_host_local(state) &&
		session->membership_version != NONE && session->member_count > 1)
	{
		network_observer_close_channel(session->observer, session->member_states[session->host_member_index].channel_index);
		network_session_enter_state_election(session);
	}
	else
	{
		network_session_close(session);
	}
}

// Reserves a place for a player and returns true if it finds a free reservation record.
// It returns false if all 16 records are in use.
// A reservation for a player already present starts out filled and uses no extra player slot.
// @retail 0x62eb0
bool network_session_add_reservation(const XUID *identity,
	c_network_game_session *session, const s_session_id *party_session_id,
	long timeout, long hopper_level)
{
	bool reserved = false;
	s_network_session_reservation *reservations = session->reservations;

	for (s_network_session_reservation *reservation = reservations;
		reservation < reservations + MAXIMUM_PLAYERS_PER_SESSION; reservation++)
	{
		if (!reservation->active)
		{
			memcpy(reservation->identity, identity, sizeof(reservation->identity));
			reservation->time = network_session_time_now();
			reservation->timeout = timeout;
			memcpy(reservation->party_session_id, party_session_id, sizeof(reservation->party_session_id));
			reservation->hopper_level = hopper_level;
			reservation->active = true;
			reservation->joined = network_session_find_player(session, (const XUID *)reservation->identity) != NONE;
			reserved = true;
			goto done;
		}
	}
done:
	return reserved;
}

// Reserves places for a group of players and returns true if all of them got one.
// If space runs out, the reservations already made for this group remain active.
// @retail 0x62e70
bool network_session_add_reservations(c_network_game_session *session,
	const XUID *identities, const s_session_id *party_session_id,
	long count, long timeout, const long *hopper_levels)
{
	bool result = true;

	for (long i = 0; i < count && result; i++)
		result = network_session_add_reservation(&identities[i], session, party_session_id, timeout, hopper_levels[i]);
	return result;
}

// Returns the index of the member whose channel uses this link connection, or NONE.
static inline long network_session_find_member_by_connection(c_network_game_session *session, long connection_index)
{
	long channel_index = network_observer_find_channel(session->observer, session->owner_index, connection_index);
	return network_session_find_member_by_channel(session, channel_index);
}

// Handles a countdown request and returns true if a live host recognizes the sender as a remote member.
// The sender's channel tells the host whether the leader made the request.
// The request can succeed without changing the countdown.
// @retail 0x5dea0
bool network_session_handle_countdown_timer(const s_network_message_countdown_timer *message,
	c_network_game_session *session, long connection_index)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long member_index = network_session_find_member_by_connection(session, connection_index);
			if (member_index != NONE && member_index != session->local_member_index)
			{
				network_session_set_countdown(session, message->start, message->countdown, message->countdown_mode,
					member_index,
					message->countdown_mode == _countdown_delay_by_player ? message->delaying_player_id : 0);
				result = true;
			}
		}
	}
	return result;
}

// Handles a disband notice and returns true if it came from the host. It cancels a pending join.
// An established peer treats it as a lost host and may elect a replacement.
// @retail 0x5e150
bool network_session_handle_session_disband(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;
	if (network_session_address_is_host(session, address))
	{
		if (network_session_address_is_joining_host(session, address))
		{
			// The repeated address test here and in the boot handler matches the original's code.
			if (network_session_address_is_joining_host(session, address))
				network_session_close(session);
		}
		else
			network_session_host_lost(session);
		result = true;
	}
	return result;
}

// Handles a boot notice and returns true if it came from the host. It ends a pending join or records
// that the host expelled this machine.
// @retail 0x5e1a0
bool network_session_handle_session_boot(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;
	if (network_session_address_is_host(session, address))
	{
		if (network_session_address_is_joining_host(session, address))
		{
			if (network_session_address_is_joining_host(session, address))
				network_session_close(session);
		}
		else
			network_session_disconnect(session, _network_session_disconnect_reason_booted);
		result = true;
	}
	return result;
}

// Handles a machine's reply that it is not the host and always returns true.
// Only the host's reply matters. A joining peer starts canceling its join, an established peer
// may start an election and a departing peer closes the session.
// @retail 0x5e5b0
bool network_session_handle_host_decline(c_network_game_session *session, long connection_index)
{
	long channel_index = network_observer_find_channel(session->observer, session->owner_index, connection_index);
	long member_index = network_session_find_member_by_channel_inline(session, channel_index);

	if (session_state_is_live(session) && !session->is_session_host())
	{
		if (member_index == session->host_member_index)
			network_session_host_lost(session);
	}
	else if (session->state == _network_session_state_joining && member_index == session->host_member_index)
	{
		network_session_leave(session, false);
	}
	return true;
}

// Marks a peer ready and returns true if a known remote peer confirms the new host during the transition.
// The new host's own bit is set from the start.
// @retail 0x5e640
bool network_session_handle_peer_ready(c_network_game_session *session, long connection_index)
{
	bool result = false;

	if (session->state == _network_session_state_host_transition)
	{
		long member_index = network_session_find_member_by_connection(session, connection_index);
		if (member_index != NONE && member_index != session->local_member_index && member_index != session->host_member_index)
		{
			session->transition.ready_mask |= 1 << member_index;
			session->member_states[member_index].needs_reestablishment = result;
			result = true;
		}
	}
	return result;
}

// Answers a machine that announces itself on a newly opened channel. The host accepts a known peer and
// sends it updates again. A machine that is not the host tries to send a decline, which names the host
// if the session is live. Returns true in both cases. False leaves the refusal to the dispatcher.
// @retail 0x5e6b0
bool network_session_handle_peer_establish(c_network_game_session *session, long connection_index)
{
	bool result = false;
	long owner = session->owner_index;
	s_network_observer *observer = session->observer;
	long channel_index = network_observer_find_channel(observer, owner, connection_index);
	long member_index = network_session_find_member_by_channel_inline(session, channel_index);

	if (session->is_session_host() && member_index != NONE && member_index != session->local_member_index)
	{
		session->member_states[member_index].needs_reestablishment = result;
		result = true;
		goto done;
	}
	if (!session->is_session_host())
	{
		s_network_message_host_decline message;
		memset(&message, 0, sizeof(message));
		message.session_id = *(s_session_id *)&session->session_id_low;
		result = true;
		message.has_details = result;
		message.recognizes_sender = member_index != NONE;
		if (SESSION_STATE_IS_LIVE(session->state))
		{
			message.has_identity = result;
			message.identity = session->members[session->host_member_index].identity;
		}
		network_observer_send_message(observer, owner, channel_index, false,
			_network_message_type_host_decline, sizeof(message), &message);
	}
done:
	return result;
}

// Records the host's refusal of a local player and always returns false. The slot must still be empty.
// network_session_interface_add_user, which repeats the request at intervals, gives up
// if it finds the refusal before its next try is due.
// @retail 0x5f120
bool network_session_handle_player_refuse(c_network_game_session *session,
	const s_network_message_player_refuse *message, long connection_index)
{
	if (session_state_is_live(session) && network_session_connection_is_host(session, connection_index))
	{
		long slot = message->slot;
		if (slot >= 0 && slot < MAXIMUM_PLAYERS_PER_MACHINE &&
			session->members[session->local_member_index].player_indices[slot] == NONE)
		{
			session->refused_players[slot].is_refused = true;
			memcpy(&session->refused_players[message->slot].user_id, message->identity, sizeof(message->identity));
		}
	}
	return false;
}

// Handles a removal request and returns true if the live host removes a player from a known remote
// member's local slot. An empty slot makes the request fail.
// @retail 0x5f190
bool network_session_handle_player_remove(c_network_game_session *session,
	long connection_index, const s_network_message_player_remove *message)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long member_index = network_session_find_member_by_connection(session, connection_index);
			if (member_index != NONE && member_index != session->local_member_index)
			{
				long slot = message->slot;
				if (slot >= 0 && slot < MAXIMUM_PLAYERS_PER_MACHINE)
				{
					long player_index = session->members[member_index].player_indices[slot];
					if (player_index != NONE)
					{
						network_session_remove_player_and_update(session, player_index);
						result = true;
					}
				}
			}
		}
	}
	return result;
}

// Returns true if this live session wants the observer to keep an idle channel open.
// A peer accepts only the host's channel. The host accepts any member's channel.
// @retail 0x5f360
bool c_network_game_session::accepts_channel(long channel_index)
{
	c_network_game_session *session = this;
	bool result = false;

	if (session_state_is_live(session))
	{
		long member_index = network_session_find_member_by_channel(session, channel_index);
		if (member_index == session->host_member_index)
			result = true;
		else if (session->local_member_index == session->host_member_index && member_index != NONE)
			result = true;
	}
	return result;
}

// Returns true if the channel qualifies for a target packet rate and extra probe traffic.
// A live host accepts any member's channel. A live peer accepts only the host's.
// @retail 0x5f3b0
bool c_network_game_session::channel_is_trusted(long channel_index)
{
	return accepts_channel(channel_index);
}

// Returns true if the channel belongs to a member and may retry its connection.
// The host retries a machine that was never connected only if its live roster entry has a player.
// A peer stops retrying once it begins to leave.
// @retail 0x5f3c0
bool c_network_game_session::channel_may_retry_connection(long channel_index, bool was_connected)
{
	c_network_game_session *session = this;
	long member_index = NONE;

	// The lookup is written out here so that the original compiler emits the scan inside the retry test.
	if (channel_index != NONE)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if (session->member_states[i].is_initialized && session->member_states[i].channel_index == channel_index)
			{
				member_index = i;
				break;
			}
		}
	}
	bool result = false;
	if (member_index != NONE)
	{
		s_session_member *member = NULL;
		if (session_state_is_live(session))
			member = &session->members[member_index];
		if (session->is_session_host() && !was_connected && (!member || !member->player_count))
			return false;
		if (network_session_has_begun_leaving(session) && !session->is_session_host())
			return false;
		result = true;
	}
	return result;
}

// Takes a peer out of the vote and returns true for a refusal from a remote member during an election.
// The stability timer restarts if the peer had agreed on the proposed host.
// @retail 0x5ece0
bool network_session_handle_election_refuse(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;

	if (session->state == _network_session_state_election)
	{
		long member_index = network_session_find_member_by_address(session, address);
		if (member_index != NONE && member_index != session->local_member_index)
		{
			dword bit = 1 << member_index;
			dword *participating_members = &session->election.participating_member_mask;
			if (*participating_members & bit)
				*participating_members &= ~bit;
			if (!(session->election.failed_member_mask & bit))
				session->election.failed_member_mask |= bit;
			if (session_peer_map_set_agreement(&session->election.map, &session->members[member_index].identity, false))
				session->election.selection_time = network_session_time_now();
			result = true;
		}
	}
	return result;
}

// Records a peer's machine properties and returns true if a live host recognizes the remote sender.
// The first report marks the properties valid even if every value matches the defaults.
// An identical repeat succeeds without advancing the roster version.
// @retail 0x5ed90 standard
bool __stdcall network_session_handle_peer_properties(c_network_game_session *session,
	long connection_index, const s_network_message_peer_properties *message)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long member_index = network_session_find_member_by_connection(session, connection_index);
			if (member_index != NONE && member_index != session->local_member_index)
			{
				s_session_member *member = &session->members[member_index];
				bool properties_became_valid = false;
				if (!member->properties_valid)
				{
					member->properties_valid = true;
					properties_became_valid = true;
				}
				if (memcmp(&member->properties, message->properties, sizeof(member->properties)) != 0)
				{
					memcpy(&member->properties, message->properties, sizeof(member->properties));
				}
				else if (!properties_became_valid)
				{
					goto success;
				}
				session->membership_version++;
				session->membership_change_count++;
			success:
				result = true;
			}
		}
	}
	return result;
}

// Makes the member that the remote leader names the new leader. Returns true if this machine hosts the live
// session, the sender leads it and the named machine is a member. Naming the current leader again also succeeds.
// @retail 0x5ee70 standard
bool __stdcall network_session_handle_delegate_leader(c_network_game_session *session,
	long connection_index, const s_network_message_peer_identity *message)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long member_index = network_session_find_member_by_connection(session, connection_index);
			long new_leader_index = network_session_find_member(session, &message->identity);
			if (member_index == session->leader_index && member_index != session->local_member_index && new_leader_index != NONE)
			{
				if (session->leader_index != new_leader_index)
				{
					session->leader_index = new_leader_index;
					session->membership_version++;
					session->membership_change_count++;
				}
				result = true;
			}
		}
	}
	return result;
}

// Records a peer's agreement and returns true if a known remote peer confirms the current handoff proposal.
// Both the index and identity of the successor must match the proposal.
// @retail 0x5e340
bool network_session_handle_host_handoff_acknowledge(c_network_game_session *session,
	long connection_index, const s_network_message_handoff *message)
{
	bool result = false;

	if (session->state == _network_session_state_host_handoff && session->handoff.is_proposed)
	{
		long member_index = network_session_find_member_by_connection(session, connection_index);
		if (member_index != NONE && member_index != session->local_member_index && member_index != session->host_member_index)
		{
			short proposed_host_index = message->member_index;
			if (proposed_host_index >= 0 && proposed_host_index < session->member_count &&
				proposed_host_index == session->handoff.selected_host_index &&
				memcmp(&message->identity, &session->members[proposed_host_index].identity,
					sizeof(s_session_member_identity)) == 0)
			{
				session->handoff.acknowledged_mask |= 1 << member_index;
				result = true;
			}
		}
	}
	return result;
}

// Handles the leader's request to boot a machine. Returns true if a remote leader names another member
// to the live host. Booting the host disconnects it. A host change or disbanding prevents peer removal.
// @retail 0x5ef20 standard
bool __stdcall network_session_handle_boot_machine(c_network_game_session *session,
	long connection_index, const s_network_message_peer_identity *message)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long member_index = network_session_find_member_by_connection(session, connection_index);
			long boot_index = network_session_find_member(session, &message->identity);
			if (member_index == session->leader_index && member_index != session->local_member_index && boot_index != NONE && boot_index != member_index)
			{
				if (boot_index == session->local_member_index)
					network_session_disconnect(session, _network_session_disconnect_reason_booted);
				else
					network_session_boot_member(session, boot_index);
				result = true;
			}
		}
	}
	return result;
}

// Closes the session once the host answers the cancellation of a join. Replies from addresses other than
// the saved host address are ignored.
// @retail 0x5c990
void network_session_handle_join_abort_reply(c_network_game_session *session, const s_network_address_and_port *address)
{
	if (session->state == _network_session_state_leaving_join)
	{
		const s_network_address_and_port *host_address;
		host_address = &session->leaving_join.host_address;
		byte from_host = false;
		unsigned long length;
		// Keep the comparison inline with the original unsigned length. The port is ignored.
		length = !(address->address_length <= host_address->address_length) ? host_address->address_length : address->address_length;
		if (address->address_length > 0)
			from_host = address->address_length == host_address->address_length && memcmp(address, host_address, length) == 0;
		if (from_host != 0)
			network_session_close(session);
	}
}

// Handles a departure request and returns true if the host removes the member. The host first tries to
// send it an acknowledgment, and tells the listener afterward.
// During disband or a host change the roster stays intact. The outgoing host strikes the member off its
// candidates and seeks another successor if it was the choice. The new host records the departure.
// @retail 0x5c9e0
bool network_session_member_leave(c_network_game_session *session, long member_index)
{
	bool result = false;

	if (!network_session_is_ending_or_moving(session))
	{
		// Removing the member can move another machine into its slot.
		s_session_id party_session_id = session->members[member_index].party_session_id;
		s_session_id message = { session->session_id_low, session->session_id_high };
		network_observer_send_message(session->observer, session->owner_index,
			session->member_states[member_index].channel_index, true,
			_network_message_type_leave_acknowledge, sizeof(message), &message);
		network_session_remove_member(session, member_index);
		if (session->listener)
			session->listener->session_client_member_left(&party_session_id);
		result = true;
	}
	else
	{
		long state = session->state;
		if (state == _network_session_state_host_handoff)
		{
			network_session_remove_host_candidate(session, member_index);
		}
		else if (state == _network_session_state_host_transition)
		{
			dword &leaving_mask = session->transition.leaving_mask;
			if (!(leaving_mask & (1 << member_index)))
				leaving_mask |= 1 << member_index;
		}
	}
	return result;
}

// Applies the groups of member properties marked by session_member_properties_build_update.
// Groups omitted from the update keep their previous values.
// @retail 0x5cac0
void session_member_properties_apply_update(s_session_member_properties *properties,
	const s_session_member_properties_update *update)
{
	if (update->names_changed)
	{
		wide_string_copy_bounded(properties->machine_name, update->machine_name, k_machine_name_length);
		wide_string_copy_bounded(properties->session_name, update->session_name, k_session_name_length);
	}
	if (update->map_status_changed)
	{
		properties->map_load_status = update->map_load_status;
		properties->map_load_percent = update->map_load_percent;
	}
	if (update->network_quality_changed)
	{
		properties->downstream_bandwidth = update->downstream_bandwidth;
		properties->estimated_bandwidth = update->estimated_bandwidth;
		properties->address_translation_mode = update->address_translation_mode;
		memcpy(properties->member_latency, update->member_latency, sizeof(properties->member_latency));
	}
	if (update->hopper_map_status_changed)
		memcpy(properties->hopper_map_status, update->hopper_map_status, sizeof(properties->hopper_map_status));
	if (update->online_round_status_changed)
		properties->online_round_status = update->online_round_status;
}

// Reacts to the opening or closing of a channel. In a live session a peer announces itself when
// its channel to the host opens. A joining peer waits until it has the roster and settings,
// then announces itself to the leader if it has a channel to it.
// When a channel closes, the host forgets the versions sent to that peer so it gets full updates
// on return. During transition it clears the peer's notification and readiness flags.
// A peer losing the host's channel clears player refusals and clock timers so it can ask again at once.
// @retail 0x5f480
void c_network_game_session::channel_connection_changed(long channel_index, long local_sequence, bool connected)
{
	c_network_game_session *session = this;
	long member_index = network_session_find_member_by_channel_inline(session, channel_index);

	if (member_index == NONE)
		return;
	if (connected)
	{
		if (SESSION_STATE_IS_LIVE(session->state) && member_index == session->host_member_index)
		{
			s_session_id id = { session->session_id_low, session->session_id_high };
			s_network_session_member_state *state = &session->member_states[member_index];
			if (state->has_channel)
				network_observer_send_message(session->observer, session->owner_index,
					state->channel_index, false, _network_message_type_peer_establish, sizeof(id), &id);
		}
	}
	else
	{
		s_network_session_member_state *state = &session->member_states[member_index];
		if (network_session_state_is_host_local(session->state))
		{
			state->last_membership_version = NONE;
			state->last_parameters_version = NONE;
			state->needs_reestablishment = true;
		}
		else if (member_index == session->host_member_index)
			network_session_reset_refusals_and_clock(session);
		if (session->state == _network_session_state_host_transition)
		{
			dword other_members = ~(1 << member_index);
			session->transition.notified_mask &= other_members;
			session->transition.ready_mask &= other_members;
		}
	}
}

// Returns the index of the member that uses the channel, or NONE. The search covers all slots because
// channels can exist before the roster arrives.
// @retail 0x5f5c0
long c_network_game_session::find_member_by_channel(long channel_index)
{
	c_network_game_session *session = this;
	long result = NONE;
	if (channel_index != NONE)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if (session->member_states[i].is_initialized && session->member_states[i].channel_index == channel_index)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Handles a peer's settings request and returns true if the live host recognizes the remote sender
// and rejects neither a roster summary nor a destination. Any peer can set or clear the matchmaking
// stop request. The host ignores other requests from peers that do not lead, even when it returns true.
// A rejected roster summary or destination leaves other accepted changes in effect.
// @retail 0x5dac0
bool network_session_handle_parameters_request(const s_network_message_parameters_request *message,
	c_network_game_session *session, long connection_index)
{
	bool result = false;
	if (session_state_is_live(session) && session->is_session_host())
	{
		// Only another member of this session can request a change.
		long channel_index = network_observer_find_channel(
			session->observer, session->owner_index, connection_index);
		long member_index = network_session_find_member_by_channel(session, channel_index);
		if (member_index != NONE && member_index != session->local_member_index)
		{
			bool changed = false;
			result = true;

			// Only the leader can change these settings.
			if (member_index == session->leader_index)
			{
				if (message->change_mode && session->session_mode != message->mode)
					network_session_set_mode(session, message->mode);

				// The host ignores change_language and accepts any language except English.
				if (message->language != _language_english && session->language != message->language)
				{
					session->language = message->language;
					changed = true;
				}
				if (message->change_privacy && session->privacy != message->privacy)
				{
					session->privacy = message->privacy;
					changed = true;
				}
				if (message->change_party_purpose && session->party_purpose != message->party_purpose)
				{
					session->party_purpose = message->party_purpose;
					changed = true;
				}
				if (message->change_end_request && session->is_end_requested != message->game_end_requested)
				{
					session->is_end_requested = message->game_end_requested;
					changed = true;
				}
				if (message->change_hopper && session->hopper_index != message->hopper_index)
				{
					session->hopper_index = message->hopper_index;
					changed = true;
				}
				if (message->change_lobby_status && session->lobby_status_code != message->lobby_status)
				{
					session->lobby_status_code = message->lobby_status;
					changed = true;
				}

				// Check a new roster summary before it replaces the old one.
				if (message->change_summary)
				{
					bool has_summary = message->has_summary;
					if (has_summary != session->has_roster_summary ||
						memcmp(session->roster_summary, message->summary, sizeof(session->roster_summary)) != 0)
					{
						if (!has_summary)
						{
							session->has_roster_summary = has_summary;
							memset(session->roster_summary, 0, sizeof(session->roster_summary));
							changed = true;
						}
						else if (session_summary_valid((const s_session_summary *)message->summary))
						{
							session->has_roster_summary = true;
							memcpy(session->roster_summary, message->summary, sizeof(session->roster_summary));
							changed = true;
						}
						else
						{
							result = false;
						}
					}
				}

				// Apply the map and rules even if the roster summary was rejected.
				if (message->change_map)
				{
					if (session->campaign_id != message->campaign_id || session->map_id != message->map_id ||
						strncmp(session->scenario_path, message->scenario_path, sizeof(session->scenario_path)) != 0)
					{
						session->campaign_id = message->campaign_id;
						session->map_id = message->map_id;
						string_copy_bounded(session->scenario_path, message->scenario_path, sizeof(session->scenario_path));
						changed = true;
					}
				}
				if (message->change_simulation_kind && session->simulation_kind != message->simulation_kind)
				{
					session->simulation_kind = message->simulation_kind;
					changed = true;
				}
				if (message->change_game_variant &&
					memcmp(session->multiplayer_rules, message->multiplayer_rules, sizeof(session->multiplayer_rules)) != 0)
				{
					memcpy(session->multiplayer_rules, message->multiplayer_rules, sizeof(session->multiplayer_rules));
					changed = true;
				}
				if (message->change_name &&
					wcsncmp(session->replicated_name, message->name, NUMBEROF(session->replicated_name)) != 0)
				{
					wchar_t *name = session->replicated_name;
					wcsncpy(name, message->name, NUMBEROF(session->replicated_name) - 1);
					name[NUMBEROF(session->replicated_name) - 1] = 0;
					changed = true;
				}
				if (message->change_editing_status &&
					memcmp(session->leader_is_editing, &message->leader_is_editing, sizeof(message->leader_is_editing)) != 0)
				{
					session->leader_is_editing[0] = message->leader_is_editing;
					changed = true;
				}
				if (message->change_difficulty && session->selected_difficulty != message->difficulty)
				{
					session->selected_difficulty = message->difficulty;
					changed = true;
				}

				// The party cannot join the session it is already in.
				if (message->change_destination)
				{
					bool has_destination = message->has_destination;
					if (has_destination != session->has_join_destination ||
						memcmp(&session->join_destination, &message->destination, sizeof(session->join_destination)) != 0)
					{
						if (!has_destination)
						{
							session->has_join_destination = has_destination;
							memset(&session->join_destination, 0, sizeof(session->join_destination));
							changed = true;
						}
						else if (network_session_id_differs(session, &message->destination))
						{
							session->has_join_destination = true;
							memcpy(&session->join_destination, &message->destination, sizeof(session->join_destination));
							changed = true;
						}
						else
						{
							result = false;
						}
					}
				}
			}

			// Any peer can set or clear the party's request to stop matchmaking.
			if (message->change_stop_request && session->is_matchmaking_stop_requested != message->matchmaking_stop_requested)
			{
				session->is_matchmaking_stop_requested = message->matchmaking_stop_requested;
				changed = true;
			}

			// Count these changes together. A mode change advances the version separately.
			if (changed)
				session->parameters_version++;
		}
	}
	return result;
}

// Checks the host's proposed successor and returns true if the index and identity match another member of a live
// session. The peer saves and tries to echo the choice unless it is leaving and is itself proposed. Outside a live
// session it requests departure and returns false, which makes a joining peer cancel its join.
// @retail 0x5e210 standard
bool __stdcall network_session_handle_host_handoff(c_network_game_session *session, const s_network_message_handoff *message)
{
	bool result = false;
	if (session_state_is_live(session))
	{
		short member_index = message->member_index;
		if (member_index >= 0 && member_index < session->member_count)
		{
			if (memcmp(&message->identity, &session->members[member_index].identity, sizeof(message->identity)) == 0 &&
				member_index != session->host_member_index)
			{
				if (member_index != session->local_member_index || !network_session_has_begun_leaving(session))
				{
					s_network_message_handoff reply;
					memset(&reply, 0, sizeof(reply));
					reply.session_id = *(s_session_id *)&session->session_id_low;
					session->pending_host_index = member_index;
					reply.member_index = message->member_index;
					reply.identity = message->identity;
					network_session_send_to_host(session, _network_message_type_peer_handoff, sizeof(reply), &reply);
				}
				result = true;
			}
		}
	}
	else
		network_session_leave(session, false);
	return result;
}

// Stores a player's controller, requested settings and voice flags. The message names only a local slot, so
// the sender's connection tells the host which machine it belongs to. Returns true if the live host finds
// a player there. An unchanged report leaves the roster version intact.
// @retail 0x5f230
bool network_session_handle_player_properties(c_network_game_session *session,
	long connection_index, const s_network_message_player_properties *message)
{
	bool result = false;
	if (session_state_is_live(session) && session->is_session_host())
	{
		long channel_index = network_observer_find_channel(
			session->observer, session->owner_index, connection_index);
		long member_index = network_session_find_member_by_channel(session, channel_index);
		if (member_index != NONE && member_index != session->local_member_index)
		{
			long slot = message->slot;
			if (slot >= 0 && slot < MAXIMUM_PLAYERS_PER_MACHINE)
			{
				long player_index = session->members[member_index].player_indices[slot];
				if (player_index != NONE)
				{
					s_network_session_player *player = &session->players[player_index];
					bool changed = false;
					if (player->controller_index != message->controller_index)
					{
						player->controller_index = message->controller_index;
						changed = true;
					}
					if (memcmp(player->requested_properties, message->properties, sizeof(player->requested_properties)) != 0)
					{
						memcpy(player->requested_properties, message->properties, sizeof(player->requested_properties));
						changed = true;
					}
					if (player->voice_flags != message->voice_flags)
					{
						player->voice_flags = message->voice_flags;
						changed = true;
					}
					if (changed)
					{
						session->membership_version++;
						session->membership_change_count++;
					}
					result = true;
				}
			}
		}
	}
	return result;
}

// Checks whether the host can accept a join request and returns the reason for any refusal.
// An exact identity match in the roster skips both capacity and reservation checks.
// @retail 0x62fe0
long network_session_evaluate_join_request(c_network_game_session *session, const s_session_join_request *request)
{
	long result = _join_refusal_none;
	if (!session->is_session_host())
		result = _join_refusal_unavailable;
	else if (session->privacy > _network_session_privacy_private)
		result = _join_refusal_closed;
	else
	{
		long state = session->state;
		if (state == _network_session_state_host_handoff || state == _network_session_state_disbanding ||
			state == _network_session_state_host_transition)
			result = _join_refusal_unavailable;
		else if (network_session_find_member(session, &request->member_identity) == NONE)
		{
			long player_count = request->player_count;
			if (network_session_would_exceed_limits(session, 1, player_count) ||
				!network_session_players_fit(session, player_count, request->player_identities, request->reserves_places))
				result = _join_refusal_full;
		}
	}
	return result;
}

// Returns true if the new host counts this member as notified of the change. The new host counts itself
// from the start. A member whose channel closes no longer counts.
static __forceinline bool session_transition_member_is_notified(s_network_session_transition_data *transition, long index)
{
	dword notified_members = transition->notified_mask;
	dword member_bit = 1 << index;
	return (bool)(notified_members & member_bit);
}

// Announces this machine as the new host to members with established channels.
// The former host must wait until all other members are ready or leaving, or until the wait expires.
// After the timeout it can receive the notice before other members.
// @retail 0x62550
void network_session_send_host_reestablish(c_network_game_session *session)
{
	s_network_session_transition_data *transition = &session->transition;
	bool notify_former_host = false;
	dword accounted_for = (1 << transition->former_host_index) | transition->leaving_mask | transition->ready_mask;
	if (accounted_for == (1 << session->member_count) - 1)
		notify_former_host = true;
	else
	{
		long start = transition->start_time;
		if (network_session_time_now() - start >= g_network_configuration.former_host_notification_time)
			notify_former_host = true;
	}
	for (long i = 0; i < session->member_count; i++)
	{
		if (i == transition->former_host_index && !notify_former_host)
			continue;
		dword bit = 1 << i;
		if (!session_transition_member_is_notified(transition, i) && session->member_states[i].has_channel)
		{
			long channel_index = session->member_states[i].channel_index;
			s_network_observer *observer = session->observer;
			if (observer->channels[channel_index].state == _network_observer_channel_state_established)
			{
				s_session_id id = { session->session_id_low, session->session_id_high };
				network_observer_send_message(observer, session->owner_index, channel_index,
					false, _network_message_type_host_reestablish, sizeof(id), &id);
				transition->notified_mask |= bit;
			}
		}
	}
}

// Makes this machine the host. Taking over from another host clears reservations and resets limits.
// With peers it counts itself as ready and asks them to confirm the change.
// It can look for a better host afterward.
// @retail 0x61570
void __stdcall network_session_become_host(c_network_game_session *session, bool should_find_better_host)
{
	if (session->member_count > 1)
	{
		bool hosting = session->is_session_host();
		long previous_host = session->host_member_index;
		if (!hosting)
		{
			network_session_reset_membership(session, true);
			session->host_member_index = session->local_member_index;
		}
		s_network_session_transition_data transition;
		memset(&transition, 0, sizeof(transition));
		transition.is_leaving = false;
		transition.start_time = network_session_time_now();
		transition.former_host_index = previous_host;
		transition.should_find_better_host = should_find_better_host;
		transition.notified_mask = 1 << session->local_member_index;
		transition.ready_mask = transition.notified_mask;
		network_session_enter_state_with_data(session,
			_network_session_state_host_transition, &transition, sizeof(transition));
		for (long i = 0; i < session->member_count; i++)
		{
			s_network_session_member_state *member = &session->member_states[i];
			if (member->has_channel &&
				session->observer->channels[member->channel_index].state == _network_observer_channel_state_closed)
				network_observer_request_channel(session->observer, member->channel_index);
		}
		network_session_send_host_reestablish(session);
	}
	else
		network_session_enter_state_hosting(session);
}

// Opens a session and returns true if this machine starts hosting and leading it. The clock starts at zero.
// Network games need a local address. The host creates the session ID and key unless given both. Offline games need
// neither address nor key. Reservations hold places for the listed players. Their timeout is in milliseconds. NONE
// holds places indefinitely and zero skips reservations. A full reservation list does not prevent hosting.
// @retail 0x59bd0
bool __stdcall network_session_host(c_network_game_session *session,
	long network_type, long uses_local_addresses, const XNKID *session_id, const XNKEY *key,
	long player_count, const XUID *identities, const long *hopper_levels,
	const s_session_id *party_session_id, long reservation_timeout)
{
	bool result = true;
	s_session_member_identity identity;

	// Only network games need a machine address and a session key.
	if (network_type == _network_session_type_offline)
	{
		memset(&identity, 0, sizeof(identity));
	}
	else
	{
		if (g_transport_globals.initialized && g_transport_globals.started)
			transport_title_address_update();
		*(XNADDR *)&identity = (*(XNADDR *)g_transport_and_bandwidth_globals.title_xnet_address);
		if (!g_transport_and_bandwidth_globals.has_own_address)
			result = false;
		else if (session_id && key)
		{
			if (!network_session_join_key(session, network_type, session_id, key, uses_local_addresses))
				result = false;
		}
		else if (!network_session_create_key(session, uses_local_addresses, network_type))
			result = false;
	}
	if (result)
	{
		// Start in a public lobby with no map or playlist selected.
		session->network_type = network_type;
		memset(&session->parameters_version, 0, sizeof(s_session_parameters_snapshot));
		session->session_mode = _network_session_mode_lobby;
		session->mode_change_count = 0;
		session->mode_start_time = network_session_time_now();
		session->parameters_version = 0;
		session->language = get_current_language();
		session->privacy = _network_session_privacy_public;
		session->max_member_count = MAXIMUM_PLAYERS_PER_SESSION;
		session->max_player_count = MAXIMUM_PLAYERS_PER_SESSION;
		session->party_purpose = _party_purpose_none;
		session->hopper_index = NONE;
		session->campaign_id = NONE;
		session->map_id = NONE;
		transport_get_random_bytes((long)sizeof(session->game_id), (byte *)&session->game_id);
		session->selected_difficulty = NONE;
		session->countdown_time_at_delay = NONE;
		session->voice_relay_index = NONE;
		session->initial_random_state = k_session_initial_random_seed;
		session->simulation_kind = _session_simulation_synchronous;
		session->is_countdown_active = false;
		session->countdown_time = k_countdown_stopped;
		session->countdown_mode = _countdown_delay_none;

		// Start the roster with this machine as both host and leader.
		memset(&session->membership_version, 0, sizeof(s_network_session_membership));
		session->has_membership_error = false;
		session->host_member_index = 0;
		session->local_member_index = 0;
		network_session_add_member(session, session->member_count, &identity, false, NONE, party_session_id);
		session->membership_change_count++;
		session->leader_index = 0;
		session->membership_version = 0;

		// With no baseline, the first updates include every setting and member.
		memset(&session->baseline_membership_version, 0, sizeof(s_network_session_membership));
		session->baseline_membership_version = NONE;
		memset(&session->baseline_parameters_version, 0, sizeof(s_session_parameters_snapshot));
		session->baseline_parameters_version = NONE;

		// Zero the session clock and try to reserve the requested places.
		long clock_offset = -network_session_time_now();
		session->has_clock_offset = true;
		session->clock_offset_milliseconds = clock_offset;
		session->creation_time = time(NULL);
		network_session_enter_state_hosting(session);
		if (reservation_timeout == NONE || reservation_timeout > 0)
			network_session_add_reservations(session, identities, party_session_id, player_count,
				reservation_timeout, hopper_levels);
	}
	return result;
}

// One owner slot of the observer. network_session_initialize moves the view along by owner_index slots,
// so owner is observer->owners[owner_index]. The view includes the fields before the owners
// to match the original's code.
struct s_network_observer_owner_view
{
	byte observer_fields[offsetof(s_network_observer, owners)];
	s_network_observer_owner owner;
};
CHECK_OFFSET(s_network_observer_owner_view, owner, offsetof(s_network_observer, owners));

// Registers the session as a channel owner without a key and returns the supplied view.
static __forceinline s_network_observer_owner_view *network_observer_owner_initialize(s_network_observer_owner_view *view,
	c_network_game_session *session)
{
	view->owner.key_index = NONE;
	view->owner.uses_local_addresses = NONE;
	view->owner.channel_owner = (c_network_channel_owner *)session;
	return view;
}

// Prepares a closed session at startup and always returns true. The owner index selects the same slot in the
// session list and in the channel observer.
// The session stays closed until it hosts a game or starts joining one.
// @retail 0x59ad0
bool network_session_initialize(c_network_game_session *session, long owner_index, s_network_observer *observer,
	s_network_session_list *session_list, long session_kind, long key_index, void *out_of_band_sender)
{
	session->session_kind = session_kind;
	session->key_index = key_index;
	session->out_of_band_sender = out_of_band_sender;
	session->observer = observer;
	session->session_list = session_list;
	session->owner_index = owner_index;
	session_list->sessions[owner_index] = session;
	s_network_observer_owner_view *owner_view = (s_network_observer_owner_view *)
		((byte *)observer + sizeof(s_network_observer_owner) * session->owner_index);
	network_observer_owner_initialize(owner_view, session);
	session->network_type = NONE;
	session->host_member_index = NONE;
	session->has_membership_error = false;
	memset(&session->membership_version, 0, sizeof(s_network_session_membership));
	memset(&session->baseline_membership_version, 0, sizeof(s_network_session_membership));
	session->baseline_membership_version = NONE;
	session->membership_version = NONE;
	memset(&session->parameters_version, 0, sizeof(s_session_parameters_snapshot));
	memset(&session->baseline_parameters_version, 0, sizeof(s_session_parameters_snapshot));
	session->parameters_version = NONE;
	session->baseline_parameters_version = NONE;
	session->state = _network_session_state_none;
	session->local_member_index = NONE;
	session->membership_change_count = 0;
	memset(session->member_states, 0, sizeof(session->member_states));
	memset(session->refused_players, 0, sizeof(session->refused_players));
	session->user_reset_count = 0;
	session->last_sync_reply_time = NONE;
	session->last_sync_request_time = NONE;
	memset(session->reservations, 0, sizeof(session->reservations));
	session->listener = 0;
	session->has_clock_offset = false;
	return true;
}

// Sends the same join request and nonce out of band at intervals while connected to the host.
// Each attempt resets the timer even if the outgoing queue rejects the message.
// @retail 0x62300
void network_session_send_join_request(c_network_game_session *session)
{
	s_network_session_joining_data *joining = session_state_joining(session);
	if (network_observer_channel_connect_status(session->observer,
		joining->host_channel_index) == _transport_connect_status_connected)
	{
		if (network_session_time_since(joining->request_time) > g_network_configuration.join_request_retry_time)
		{
			s_network_message_joining_request message;
			memset(&message, 0, sizeof(message));
			message.version = k_session_query_version;
			message.session_id = *(s_session_id *)&session->session_id_low;
			message.request = joining->request;
			network_message_out_of_band_queue(session->out_of_band_sender, (long)&joining->host_address,
				_network_message_type_join_request, sizeof(message), &message);
			joining->request_count++;
			joining->request_time = network_session_time_now();
		}
	}
}

// Retries the join while connected until the first roster and settings arrive or time runs out.
// The connection timeout runs from the join start, the update timeout from the first connection.
// Once established, the peer signals the leader if it has a channel to the leader.
// @retail 0x617c0
void network_session_update_joining(c_network_game_session *session)
{
	s_network_session_joining_data *joining = session_state_joining(session);
	if (network_observer_channel_connect_status(session->observer,
		joining->host_channel_index) != _transport_connect_status_connected)
	{
		if (network_session_time_since(joining->start_time) > g_network_configuration.join_channel_wait_time)
		{
			session->leave(false);
			return;
		}
	}
	else
	{
		if (joining->channel_connected_time == k_join_channel_time_unset)
			joining->channel_connected_time = network_session_time_now();
		if (session->membership_version != NONE && session->parameters_version != NONE)
		{
			network_session_enter_state_established(session);
			s_session_id id = { session->session_id_low, session->session_id_high };
			s_network_session_member_state *member = &session->member_states[session->leader_index];
			if (member->has_channel)
				network_observer_send_message(session->observer, session->owner_index, member->channel_index,
					false, _network_message_type_peer_establish, sizeof(id), &id);
		}
		else if (network_session_time_since(joining->channel_connected_time) > g_network_configuration.join_state_wait_time)
		{
			session->leave(false);
			return;
		}
	}
	if (session->state == _network_session_state_joining)
		network_session_send_join_request(session);
}

// Draws the random nonce that marks one attempt to join. The call that supplies it stays separate
// to match the original's code.
#pragma inline_depth(0)
static __forceinline void join_request_generate_nonce(byte *buffer)
{
	transport_get_random_identifier(buffer);
}
#pragma inline_depth(255)

// Starts the join with a temporary roster containing the host and this machine.
// A later cancellation repeats the request nonce. The host identifies the machine by address.
// @retail 0x61050
void network_session_enter_state_joining(c_network_game_session *session, long channel_index,
	const s_session_member_identity *host, const s_session_join_request *request, const s_network_address_and_port *address)
{
	s_network_session_joining_data joining;
	memset(&joining, 0, sizeof(joining));
	joining.host_channel_index = channel_index;
	joining.host_identity = *host;
	joining.host_address = *address;
	joining.start_time = network_session_time_now();
	joining.channel_connected_time = k_join_channel_time_unset;
	joining.request = *request;
	join_request_generate_nonce((byte *)joining.request.nonce);
	session->user_reset_count++;
	memset(session->refused_players, 0, sizeof(session->refused_players));
	session->host_member_index = k_joining_host_index;
	session->last_sync_reply_time = NONE;
	session->last_sync_request_time = NONE;
	network_session_add_member(session, k_joining_host_index, host, true, channel_index, 0);
	network_session_add_member(session, k_joining_local_index, &request->member_identity, false, NONE, 0);
	session->local_member_index = k_joining_local_index;
	network_session_enter_state_with_data(session, _network_session_state_joining, &joining, sizeof(joining));
	network_session_send_join_request(session);
}

// Admits a machine and returns true if it gets or keeps a roster slot.
// During the grace period a matching identity keeps its slot while awaiting properties,
// even if the rest of the request differs. A returning machine needs a channel.
// A failed replacement can remove the old member. Only failure writes refusal_reason.
// @retail 0x5c720
bool __stdcall network_session_admit_machine(c_network_game_session *session, const s_session_member_identity *identity,
	long player_count, const XUID *identities, const long *hopper_levels, bool reserves_places,
	long reservation_timeout, const s_session_id *party_session_id, long *refusal_reason)
{
	bool result = true;
	s_machine_address machine = identity->machine;
	long member_index = network_session_find_member_by_machine(session, &machine);
	long channel_index;

	// Find a channel before adding a slot to the roster.
	if (member_index == NONE)
	{
		long owner = session->owner_index;
		s_network_observer *observer = session->observer;
		channel_index = network_observer_attach_channel(observer, owner, (const XNADDR *)identity);
		if (channel_index == NONE)
		{
			result = false;
			*refusal_reason = _join_refusal_no_channel;
			goto done;
		}
	}
	else
	{
		s_network_session_member_state *state = &session->member_states[member_index];
		if (!state->has_channel)
		{
			result = false;
			*refusal_reason = _join_refusal_member_without_channel;
			goto done;
		}

		// Keep the existing connection if the full machine identity matches and the host
		// is still waiting for properties within the grace period.
		if (!memcmp(&session->members[member_index].identity, identity, sizeof(*identity)))
		{
			long join_time = state->join_time;
			long now = network_session_time_now();
			if (!session->members[member_index].properties_valid &&
				now - join_time < g_network_configuration.member_properties_grace_time)
				goto done;
		}

		// Remove the old entry and close any open connection on the channel for the returning address.
		// The request at the end asks for a fresh connection.
		network_session_remove_member(session, member_index);
		channel_index = network_observer_attach_channel(session->observer, session->owner_index, (const XNADDR *)identity);
		if (channel_index != NONE)
			network_observer_close_channel(session->observer, channel_index);
		else
		{
			result = false;
			*refusal_reason = _join_refusal_no_channel;
			goto done;
		}
	}

	// Try to replace each player's first active reservation. Failure still allows admission.
	if (reserves_places)
	{
		for (long i = 0; i < player_count; i++)
		{
			s_network_session_reservation *reservation;
			if (network_session_find_reservation(session, &identities[i], &reservation))
			{
				// The repeated reservation lookup matches the original's code.
				reservation = 0;
				if (network_session_find_reservation(session, &identities[i], &reservation))
					reservation->active = false;
			}
			network_session_add_reservation(&identities[i], session, party_session_id,
				reservation_timeout, hopper_levels[i]);
		}
	}

	// Publish the new member and start its channel.
	network_session_add_member(session, session->member_count, identity, true, channel_index, party_session_id);
	network_observer_request_channel(session->observer, channel_index);
	session->membership_version++;
	session->membership_change_count++;
done:
	return result;
}

// Answers a join request and returns true if the host admits the machine.
// Only refusals get a reply. The host sends the supplied nonzero reason or the reason admission fails.
// address_pointer points to the s_network_address_and_port to reply to, passed as a long.
// @retail 0x630f0
bool network_session_reply_join_request(c_network_game_session *session, long address_pointer,
	const s_session_join_request *request, long refusal_reason)
{
	bool result = false;
	if (refusal_reason == _join_refusal_none && network_session_admit_machine(session,
		&request->member_identity, request->player_count,
		request->player_identities, request->hopper_levels,
		request->reserves_places, request->reservation_timeout,
		(const s_session_id *)request->party_session_id, &refusal_reason))
		result = true;
	else
	{
		s_network_message_join_refusal message;
		memset(&message, 0, sizeof(message));
		message.session_id.low = session->session_id_low;
		message.session_id.high = session->session_id_high;
		message.reason = refusal_reason;
		network_message_out_of_band_queue(session->out_of_band_sender, address_pointer,
			_network_message_type_join_refuse, sizeof(message), &message);
	}
	return result;
}

#pragma inline_depth(0)
// Handles a host announcement and returns true if the sender's address matches the host afterward.
// A peer tries to confirm even a repeat and resumes updates on a host change unless leaving.
// The former host announces its successor before stepping down and starting any pending departure.
// Calls during a change of host stay out of line to match the original's code.
// @retail 0x5e3f0
bool __stdcall network_session_handle_host_reestablish(c_network_game_session *session,
	const s_network_address_and_port *address)
{
	long sender_index = network_session_find_member_by_address(session, address);
	bool was_host = false;
	bool leave_after_handoff = false;

	// Peers can accept a replacement if the host stops responding.
	if (sender_index != NONE && sender_index != session->local_member_index)
	{
		long state = session->state;
		bool accept_host = false;
		if (state == _network_session_state_election)
			accept_host = true;
		else if (SESSION_STATE_IS_LIVE(state))
		{
			long host_index = session->host_member_index;
			if (sender_index != host_index)
			{
				if (sender_index == session->pending_host_index)
					accept_host = true;
				else if (!session->is_session_host())
				{
					s_network_session_member_state *host_state = &session->member_states[host_index];
					// The live session already has a slot for its host.
					__assume(host_state != NULL);
					long owner = session->owner_index;
					if (!network_observer_channel_is_responsive(session->observer, owner, host_state->channel_index))
						accept_host = true;
				}
			}
		}

		// The old host tells its peers who will take over before it steps down.
		if (accept_host)
		{
			if (session->is_session_host())
			{
				s_network_message_host_decline message;
				memset(&message, 0, sizeof(message));
				message.session_id = *(s_session_id *)&session->session_id_low;
				message.has_details = true;
				message.recognizes_sender = true;
				message.has_identity = true;
				memcpy(&message.identity, &session->members[sender_index].identity, sizeof(message.identity));
				network_session_send_to_members(session, _send_on_channel,
					_network_message_type_host_decline, sizeof(message), &message);
				was_host = true;
				if (session->state == _network_session_state_host_handoff && (byte)session->handoff.is_leaving)
					leave_after_handoff = true;
			}
			session->host_member_index = sender_index;
			session->pending_host_index = NONE;
			if (was_host)
				network_session_reset_membership(session, false);
			if (session->state != _network_session_state_leaving)
				network_session_enter_state_established(session);
		}
	}

	// Confirm even a repeated notice if a channel exists, then begin any pending departure.
	if (network_session_address_is_host(session, address))
	{
		s_session_id id = { session->session_id_low, session->session_id_high };
		s_network_session_member_state *member_state = &session->member_states[session->host_member_index];
		if (member_state->has_channel)
			network_observer_send_message(session->observer, session->owner_index, member_state->channel_index,
				false, _network_message_type_peer_reestablish, sizeof(id), &id);
		if (leave_after_handoff)
			session->leave(false);
		return true;
	}
	return false;
}
#pragma inline_depth()

// Converts the host's XNADDR to a destination address and returns true if it finds a nonzero secure IPv4 address.
// A key index of NONE makes it try registry keys in order until one works. The definition is in xnet_key_registry.cpp.
bool transport_security_find_address(long key_index, long uses_local_addresses,
	word port, const XNADDR *xnaddr, s_network_address_and_port *address);

// Returns the current network time in milliseconds, or the fixed value when the clock is fixed.
// The second declaration tells the original compiler to inline the clock read from here on.
__forceinline long network_session_time_now(void);

// Starts a remote join and returns true on entering the joining state.
// Even a failed attempt can close the first local session with the same ID.
// Completion requires a host connection and the first roster and settings.
// Address resolution fails for sessions using local addresses.
// @retail 0x59e50
bool __stdcall network_session_join(c_network_game_session *session, long network_type, long uses_local_addresses,
	const XNKID *session_id, const XNKEY *key, const s_session_member_identity *host,
	long player_count, const XUID *identities, const long *hopper_levels, const long *hopper_ratings,
	bool reserves_places, long reservation_timeout, const s_session_id *party_session_id,
	const void *matchmaking_details)
{
	bool result = false;

	// A session ID must identify just one local session.
	c_network_game_session *existing_session = network_session_manager_find_session(
		session->session_list, (const s_session_id *)session_id);
	if (existing_session)
		network_session_close(existing_session);
	if (g_transport_globals.initialized && g_transport_globals.started)
		transport_title_address_update();
	XNADDR identity = (*(XNADDR *)g_transport_and_bandwidth_globals.title_xnet_address);
	if (g_transport_and_bandwidth_globals.has_own_address)
	{
		// The peer uses the new key to find the host and rejects a loopback address.
		network_session_release_key(session);
		if (transport_security_register_key(session->key_index, uses_local_addresses, false, session_id, key))
		{
			network_session_set_key(session, uses_local_addresses, session_id, key);
			s_network_address_and_port address;
			if (transport_security_find_address(session->key_index, uses_local_addresses,
				k_message_gateway_port, (const XNADDR *)host, &address))
			{
				bool loopback = false;
				if (address.address_length == k_ipv4_address_length)
					loopback = address.ipv4_address == k_ipv4_loopback_address;
				if (!loopback)
				{
					long owner = session->owner_index;
					s_network_observer *observer = session->observer;
					long host_channel_index = network_observer_attach_channel(observer, owner, (const XNADDR *)host);
					if (host_channel_index == NONE)
						result = false;
					else
					{
						// The peer waits for the host's roster and settings.
						session->network_type = network_type;
						memset(&session->parameters_version, 0, sizeof(s_session_parameters_snapshot));
						session->parameters_version = NONE;
						session->has_membership_error = false;
						memset(&session->membership_version, 0, sizeof(s_network_session_membership));
						session->membership_version = NONE;
						session->host_member_index = NONE;
						memset(session->member_states, 0, sizeof(session->member_states));
						session->local_member_index = NONE;
						session->clock_offset_milliseconds = -network_session_time_now();
						session->has_clock_offset = true;

						// The party can reserve places for later arrivals.
						s_session_join_request request;
						memset(&request, 0, sizeof(request));
						request.player_count = player_count;
						memcpy(request.player_identities, identities, player_count * sizeof(*identities));
						memcpy(request.hopper_levels, hopper_levels, player_count * sizeof(long));
						memcpy(request.hopper_ratings, hopper_ratings, player_count * sizeof(long));
						request.reserves_places = reserves_places;
						if (reserves_places)
							request.reservation_timeout = reservation_timeout;
						memcpy(request.party_session_id, party_session_id, sizeof(*party_session_id));
						memcpy(&request.member_identity, &identity, sizeof(identity));
						if (matchmaking_details)
							memcpy(&request.details, matchmaking_details, sizeof(request.details));
						network_session_enter_state_joining(session, host_channel_index, host, &request, &address);
						result = true;
					}
				}
			}
		}
	}

	// Release the key if the peer fails to enter the joining state.
	if (!result)
		network_session_release_key(session);
	return result;
}

// Checks an incoming join request and always returns true.
// In the PC version the host silently drops a request if it cannot resolve the sender's address
// or the sender's identity differs from the one in the request.
// The host sends a refusal if the admission checks fail. Otherwise it passes the request to
// the listener or tries to admit the machine itself if there is no listener.
// @retail 0x63080
bool __stdcall network_session_handle_join_request(c_network_game_session *session,
	const s_network_message_session_query *message,
	const s_network_address_and_port *address)
{
	s_session_join_request request;
	// The dispatcher passes the common query header at the start of the join message.
	memcpy(&request, &((const s_network_message_joining_request *)message)->request, sizeof(request));
	PORT_RETURN_IF(!join_request_names_its_sender(&request, address, session->uses_local_addresses), true);
	long reason = network_session_evaluate_join_request(session, &request);
	if (reason == _join_refusal_none && session->listener)
		session->listener->session_client_receive_join_request(address, &request);
	else
		network_session_reply_join_request(session, (long)address, &request, reason);
	return true;
}

// Counts the set bits. Defined in network_session_membership.cpp.
inline long count_bits(dword value);

// Seeks a successor and asks peers to confirm the choice. The host considers only peers
// it has sent the latest roster and settings. If the host plans to stay, its successor
// must also outrank it and report reaching every member.
// @retail 0x61ac0
void __stdcall network_session_update_host_handoff(c_network_game_session *session)
{
	s_network_session_handoff_data *handoff = &session->handoff;
	bool search_over = false;

	// This host competes only if it plans to stay.
	if (handoff->selected_host_index == NONE)
	{
		if (handoff->candidate_mask)
		{
			long selected = handoff->is_leaving ? NONE : session->local_member_index;
			// The first word of a member's latency report marks the machines it can reach.
			// A host that stays requires the candidate to reach every machine.
			dword eligible_mask = 0;
			for (long i = 0; i < session->member_count; i++)
			{
				if ((handoff->candidate_mask & (1 << i)) &&
					session->member_states[i].last_membership_version == session->membership_version &&
					session->member_states[i].last_parameters_version == session->parameters_version &&
					(handoff->is_leaving ||
						((dword *)session->members[i].properties.member_latency)[_reachable_member_mask] == (1u << session->member_count) - 1))
				{
					eligible_mask |= 1 << i;
					if (selected == NONE ||
						network_session_member_is_better_host(session->members, i, selected, session->member_count))
						selected = i;
				}
			}
			if (selected == session->local_member_index)
			{
				if (eligible_mask == handoff->candidate_mask)
					search_over = true;
			}
			else if (selected != NONE)
			{
				handoff->selected_host_index = selected;
				handoff->candidate_mask &= ~(1 << selected);
			}
		}
		else
			search_over = true;
	}

	if (handoff->selected_host_index != NONE)
	{
		// Propose once to each peer with a channel and count the host's vote.
		if (!handoff->is_proposed)
		{
			s_network_message_handoff message;
			memset(&message, 0, sizeof(message));
			message.session_id = *(s_session_id *)&session->session_id_low;
			message.member_index = (short)handoff->selected_host_index;
			message.identity = session->members[handoff->selected_host_index].identity;
			network_session_send_to_members(session, _send_on_channel,
				_network_message_type_host_handoff, sizeof(message), &message);
			handoff->is_proposed = true;
			handoff->proposal_time = network_session_time_now();
			handoff->acknowledged_mask = 1 << session->local_member_index;
		}

		// Before the deadline every member must agree.
		if (handoff->is_proposed && !handoff->is_committed)
		{
			long proposal_start = handoff->proposal_time;
			long elapsed = network_session_time_now() - proposal_start;
			bool confirm_handoff = false;
			if (handoff->acknowledged_mask == (1u << session->member_count) - 1)
				confirm_handoff = true;
			// At the deadline the successor's reply decides the handoff.
			else if (elapsed >= g_network_configuration.host_proposal_wait_time)
			{
				if (handoff->acknowledged_mask & (1 << handoff->selected_host_index))
					confirm_handoff = true;
				else
					network_session_remove_host_candidate(session, handoff->selected_host_index);
			}

			// Send the order only to the successor. Commit even if it has no channel.
			if (confirm_handoff)
			{
				s_session_id id = *(s_session_id *)&session->session_id_low;
				s_network_session_member_state *member = &session->member_states[handoff->selected_host_index];
				if (member->has_channel)
					network_observer_send_message(session->observer, session->owner_index, member->channel_index, false,
						_network_message_type_host_transition, sizeof(id), &id);
				handoff->is_committed = true;
				handoff->commit_time = network_session_time_now();
				session->pending_host_index = handoff->selected_host_index;
			}
		}

		// The search resumes if the successor never takes over.
		if (handoff->is_committed)
		{
			long commit_time = handoff->commit_time;
			if (network_session_time_now() - commit_time >= g_network_configuration.host_commit_wait_time)
				network_session_remove_host_candidate(session, handoff->selected_host_index);
		}
	}
	else
	{
		long search_start = handoff->search_start_time;
		if (network_session_time_now() - search_start >= g_network_configuration.successor_search_time)
			search_over = true;
	}

	// Without a successor the host must stay or disband the session.
	if (search_over)
	{
		bool leave = handoff->is_leaving;
		network_session_enter_state_hosting(session);
		if (leave)
			session->leave(true);
	}
}

// Advances the election after the host is lost. Each peer circulates its choice in a peer map (s_session_peer_map).
// The map names the proposed host and marks the machines it can reach and those that agree on it.
// This machine must propose itself and have every surviving member's vote, including its own, to take over.
// The former host starts marked as failed. With any failures, both the reply deadline and the stability timer must
// expire.
// A new choice or changed vote restarts the stability timer. A timeout alone does not.
// If the chosen host fails, this machine proposes itself again.
// @retail 0x61ef0
void __stdcall network_session_update_election(c_network_game_session *session)
{
	// The masks below shift a local to match the original's code.
	long one = 1;
	// The original shares this flag between the later host search and out-of-band delivery.
	bool yes = true;
	s_network_session_election_data *election = &session->election;

	// Mark silent peers as failed. participating_member_mask includes this machine and peers with recent valid
	// proposals.
	// Each participating peer gets one timeout from its last proposal. Other peers that have not already failed
	// get one timeout from the start.
	for (long i = 0; i < session->member_count; i++)
	{
		if (i != session->local_member_index)
		{
			// The original reads the mask from memory again for each remote member.
			dword participating = *(volatile dword *)&election->participating_member_mask;
			dword bit = one << i;
			if (participating & bit)
			{
				if (network_session_time_since(election->answer_times[i]) >= g_network_configuration.election_peer_wait_time)
				{
					election->participating_member_mask &= ~bit;
					election->failed_member_mask |= bit;
				}
				if (election->participating_member_mask & bit)
					continue;
			}
			if (!(election->failed_member_mask & bit) &&
				network_session_time_since(election->start_time) >= g_network_configuration.election_peer_wait_time)
				election->failed_member_mask |= bit;
		}
	}

	// Look up each vote by machine because the peer map and roster can list machines in different orders.
	if (election->selected_host_index == session->local_member_index)
	{
		long failed_count = 0;
		long missing_votes = 0;
		s_session_peer_map *map = &election->map;
		for (long i = 0; i < session->member_count; i++)
		{
			if (election->failed_member_mask & (one << i))
				failed_count++;
			else
			{
				long machine_index = session_peer_map_find_machine(map, &session->members[i].identity);
				bool agrees = false;
				if (machine_index != NONE)
					agrees = (map->agreement_mask & (one << machine_index)) != 0;
				if (!agrees)
					missing_votes++;
			}
		}

		// With failures, wait for both the reply deadline and a stable vote.
		if ((failed_count <= 0 ||
			(network_session_time_since(election->start_time) >= g_network_configuration.election_peer_wait_time &&
				network_session_time_since(election->selection_time) >= g_network_configuration.election_stability_time)) &&
			!missing_votes)
			network_session_become_host(session, yes);
	}
	// Propose this machine again if the selected host dropped out.
	else if (election->failed_member_mask & (one << election->selected_host_index))
	{
		election->selected_host_index = network_session_build_peer_map(session, &election->map);
		election->selection_time = network_session_time_now();
	}
	if (session->state == _network_session_state_election)
	{
		// Send sooner when the choice or the votes have changed.
		if (!election->send_time ||
			network_session_time_since(election->send_time) >= g_network_configuration.election_resend_time ||
			(election->selection_time - election->send_time > 0 &&
				network_session_time_since(election->send_time) >= k_election_early_resend_time))
		{
			s_network_message_election message;
			memset(&message, 0, sizeof(message));
			message.session_id = *(s_session_id *)&session->session_id_low;
			memcpy(&message.map, &election->map, sizeof(message.map));
			for (long i = 0; i < session->member_count; i++)
			{
				s_network_session_member_state *member = &session->member_states[i];
				if (member->has_channel)
					network_observer_send_message(session->observer, session->owner_index, member->channel_index,
						yes, _network_message_type_election, sizeof(message), &message);
			}
			election->send_time = network_session_time_now();
		}

		// Close the session if the election is still open at the deadline.
		if (network_session_time_since(election->start_time) >= g_network_configuration.host_election_time)
			network_session_close(session);
	}
}

// Applies the host's changes to a copy of this peer's settings and returns true if they are valid. A mismatched
// base version, invalid roster summary or destination pointing back to this session makes the update fail.
// @retail 0x5d5a0
bool __stdcall network_session_merge_parameters_update(c_network_game_session *session,
	const byte *update_bytes, byte *output_data)
{
	s_session_parameters_snapshot *output = (s_session_parameters_snapshot *)output_data;
	const s_message_parameters_update *update = (const s_message_parameters_update *)update_bytes;
	bool result = false;

	// Start with the local settings. A partial update needs the version it was built against.
	memcpy(output, &session->parameters_version, sizeof(*output));
	if (update->base_version != NONE && update->base_version != session->parameters_version)
		goto done;
	output->version = update->update_version;
	bool valid = true;

	// Start the mode timer on this machine when it receives the change.
	if (update->has_mode_update_byte)
	{
		output->mode = update->mode;
		output->mode_change_count = update->mode_change_count;
		output->mode_start_time = network_session_time_now();
	}

	// Apply lobby settings and the limits on machines and players.
	if (update->has_language_byte)
		memcpy(&output->language, &update->language, sizeof(output->language));
	if (update->has_privacy_byte)
		memcpy(&output->privacy, &update->privacy, sizeof(output->privacy));
	if (update->has_capacity_limits_byte)
		memcpy(&output->max_member_count, &update->max_member_count,
			sizeof(output->max_member_count) + sizeof(output->max_player_count));
	if (update->has_listing_update_byte)
	{
		output->has_listing_id = update->has_listing_id_byte;
		if (update->has_listing_id_byte)
			memcpy(output->listing_id, update->listing_id, sizeof(output->listing_id));
	}
	if (update->has_party_purpose_byte)
		memcpy(&output->party_purpose, &update->party_purpose, sizeof(output->party_purpose));
	if (update->has_end_request_update_byte)
		memcpy(&output->is_end_requested, &update->is_end_requested_byte, sizeof(output->is_end_requested));

	// Apply the playlist and the party's progress through matchmaking.
	if (update->has_hopper_update_byte)
		memcpy(&output->hopper_index, &update->hopper_index, sizeof(output->hopper_index));
	if (update->has_stop_request_update_byte)
		memcpy(&output->is_matchmaking_stop_requested, &update->is_matchmaking_stop_requested_byte,
			sizeof(output->is_matchmaking_stop_requested));
	if (update->has_lobby_status_update_byte)
		memcpy(&output->lobby_status_code, &update->lobby_status_code, sizeof(output->lobby_status_code));
	if (update->has_matchmaking_progress_byte)
	{
		switch (update->progress.kind)
		{
		case _matchmaking_progress_searching:
			matchmaking_progress_set_searching(&output->progress, update->progress.search_step,
				update->progress.maximum_search_step, update->progress.valid_result_count,
				update->progress.public_player_count);
			break;
		case _matchmaking_progress_gathering:
			matchmaking_progress_set_gathering(&output->progress, update->progress.remaining_gather_time);
			break;
		case _matchmaking_progress_waiting_to_start:
			matchmaking_progress_set_waiting_to_start(&output->progress, update->progress.remaining_start_time);
			break;
		case _matchmaking_progress_waiting_for_members:
			matchmaking_progress_set_waiting_for_members(&output->progress);
			break;
		default:
			output->progress.kind = _matchmaking_progress_none;
			output->progress.search_step = 0;
			output->progress.maximum_search_step = 0;
			output->progress.valid_result_count = 0;
			output->progress.public_player_count = 0;
			output->progress.remaining_gather_time = 0;
			output->progress.remaining_start_time = 0;
			break;
		}
	}

	// Each player in a roster summary must belong to a listed party, with levels and ratings absent or in range.
	if (update->has_summary_update_byte)
	{
		if (!update->has_roster_summary_byte)
		{
			output->has_roster_summary = false;
			memset(output->roster_summary, 0, sizeof(output->roster_summary));
		}
		else if (session_summary_valid((const s_session_summary *)(update->roster_summary)))
		{
			output->has_roster_summary = true;
			memcpy(output->roster_summary, update->roster_summary, sizeof(output->roster_summary));
		}
		else
			valid = false;
	}
	if (update->has_round_update_byte)
	{
		byte has_round_id = update->has_round_id_byte;
		output->has_round_id = has_round_id;
		if (!has_round_id)
			memset(output->round_id, 0, sizeof(output->round_id));
		else
			memcpy(output->round_id, update->round_id, sizeof(output->round_id));
	}

	// Apply the map, game ID, seed, simulation kind, rules and name from the host.
	if (update->has_map_update_byte)
	{
		output->campaign_id = update->campaign_id;
		output->map_id = update->map_id;
		char *scenario_path = output->scenario_path;
		strncpy(scenario_path, update->scenario_text, sizeof(output->scenario_path));
		scenario_path[sizeof(output->scenario_path) - 1] = 0;
	}
	if (update->has_game_id_byte)
		memcpy(&output->game_id_low, update->game_id, sizeof(update->game_id));
	if (update->has_initial_random_state_byte)
		memcpy(&output->initial_random_state, &update->initial_random_state, sizeof(output->initial_random_state));
	if (update->has_simulation_kind_byte)
		memcpy(&output->simulation_kind, &update->simulation_kind, sizeof(output->simulation_kind));
	if (update->has_multiplayer_rules_byte)
		memcpy(output->multiplayer_rules, update->multiplayer_rules, sizeof(output->multiplayer_rules));
	if (update->has_name_byte)
	{
		wchar_t *name = output->replicated_name;
		wcsncpy(name, update->name_text, NUMBEROF(output->replicated_name) - 1);
		name[NUMBEROF(output->replicated_name) - 1] = 0;
	}

	// Replace the entire game roster, even if the host has cleared it.
	if (update->has_roster_update_byte)
	{
		output->has_game_roster = update->has_game_roster_byte;
		memcpy(output->game_machines, update->game_machines, sizeof(output->game_machines));
		memcpy(output->game_players, update->game_players, sizeof(output->game_players));
	}
	if (update->has_editing_status_byte)
		output->leader_is_editing = update->leader_is_editing_byte;
	if (update->has_difficulty_update_byte)
		output->selected_difficulty = update->selected_difficulty_bits;

	// A player delay carries the player's identity and the time. A delay for machines without the map ready
	// carries only the time.
	if (update->has_countdown_update_byte)
	{
		output->is_countdown_active = update->is_countdown_active_byte;
		output->countdown_time = update->countdown_time;
		long delay_mode = update->countdown_mode;
		output->countdown_mode = delay_mode;
		if (delay_mode == _countdown_delay_by_player)
		{
			output->countdown_time_at_delay = update->countdown_time_at_delay;
			memcpy(output->delaying_player_id, update->delaying_player_id, sizeof(output->delaying_player_id));
		}
		else
		{
			if (delay_mode == _countdown_delay_by_machines)
				output->countdown_time_at_delay = update->countdown_time_at_delay;
			else
				output->countdown_time_at_delay = NONE;
			memset(output->delaying_player_id, 0, sizeof(output->delaying_player_id));
		}
	}

	// Reject a destination that points back to this same session.
	if (update->has_destination_update_byte)
	{
		if (!update->has_join_destination_byte)
		{
			output->has_join_destination = false;
			memset(output->join_destination, 0, sizeof(output->join_destination));
		}
		else
		{
			// This computes &update->join_destination from the start of the message to match the original's code.
			const s_session_join_destination *destination = (const s_session_join_destination *)
				(update_bytes + offsetof(s_message_parameters_update, join_destination));
			if (network_session_id_differs(session, destination))
			{
				output->has_join_destination = true;
				memcpy(output->join_destination, destination, sizeof(output->join_destination));
			}
			else
				valid = false;
		}
	}
	if (update->has_voice_relay_update_byte)
		output->voice_relay_index = update->voice_relay_index;
	result = valid;
done:
	return result;
}

// Builds the host's message about the settings. It holds only the groups that differ from the previous settings.
// With no previous copy, the base version is NONE and the update includes every group.
// @retail 0x609e0
void __stdcall network_session_build_parameters_update(c_network_game_session *session,
	const byte *current_data, const byte *previous_data, byte *update_bytes)
{
	s_message_parameters_update *update = (s_message_parameters_update *)update_bytes;
	const s_session_parameters_snapshot *previous = (const s_session_parameters_snapshot *)previous_data;
	const s_session_parameters_snapshot *current = (const s_session_parameters_snapshot *)current_data;

	// Give the new version and the required base version, or NONE for a full update.
	memset(update, 0, sizeof(*update));
	memcpy(&update->header, &session->session_id_low, sizeof(update->header));
	update->update_version = current->version;
	long base_version;
	if (!previous)
		base_version = NONE;
	else
		base_version = previous->version;
	update->base_version = base_version;

	// A return to the same mode can still require a fresh acknowledgement.
	if (!previous || (current->mode_change_count != previous->mode_change_count || current->mode != previous->mode))
	{
		update->has_mode_update_byte = true;
		memcpy(&update->mode, &current->mode, sizeof(update->mode));
		memcpy(&update->mode_change_count, &current->mode_change_count, sizeof(update->mode_change_count));
		update->requires_mode_acknowledgement_byte = session->awaiting_mode_acks_byte;
	}

	// Include the lobby settings, capacity and online listing when they change.
	if (!previous || memcmp(&current->language, &previous->language, sizeof(current->language)))
	{
		update->has_language_byte = true;
		memcpy(&update->language, &current->language, sizeof(update->language));
	}
	if (!previous || memcmp(&current->privacy, &previous->privacy, sizeof(current->privacy)))
	{
		update->has_privacy_byte = true;
		memcpy(&update->privacy, &current->privacy, sizeof(update->privacy));
	}
	if (!previous || (current->max_member_count != previous->max_member_count ||
		current->max_player_count != previous->max_player_count))
	{
		update->has_capacity_limits_byte = true;
		memcpy(&update->max_member_count, &current->max_member_count,
			sizeof(update->max_member_count) + sizeof(update->max_player_count));
	}
	if (!previous || current->has_listing_id != previous->has_listing_id ||
		memcmp(current->listing_id, previous->listing_id, sizeof(current->listing_id)))
	{
		update->has_listing_update_byte = true;
		byte listing_present = current->has_listing_id;
		update->has_listing_id_byte = listing_present;
		if (listing_present)
			memcpy(update->listing_id, current->listing_id, sizeof(update->listing_id));
	}
	if (!previous || memcmp(&current->party_purpose, &previous->party_purpose, sizeof(current->party_purpose)))
	{
		update->has_party_purpose_byte = true;
		memcpy(&update->party_purpose, &current->party_purpose, sizeof(update->party_purpose));
	}
	if (!previous || memcmp(&current->is_end_requested, &previous->is_end_requested, sizeof(current->is_end_requested)))
	{
		update->has_end_request_update_byte = true;
		memcpy(&update->is_end_requested_byte, &current->is_end_requested, sizeof(update->is_end_requested_byte));
	}

	// Report the playlist, stop request and matchmaking status.
	if (!previous || memcmp(&current->hopper_index,
		&previous->hopper_index, sizeof(current->hopper_index)))
	{
		update->has_hopper_update_byte = true;
		memcpy(&update->hopper_index, &current->hopper_index, sizeof(update->hopper_index));
	}
	if (!previous || memcmp(&current->is_matchmaking_stop_requested,
		&previous->is_matchmaking_stop_requested, sizeof(current->is_matchmaking_stop_requested)))
	{
		update->has_stop_request_update_byte = true;
		memcpy(&update->is_matchmaking_stop_requested_byte, &current->is_matchmaking_stop_requested,
			sizeof(update->is_matchmaking_stop_requested_byte));
	}
	if (!previous || memcmp(&current->lobby_status_code, &previous->lobby_status_code, sizeof(current->lobby_status_code)))
	{
		update->has_lobby_status_update_byte = true;
		memcpy(&update->lobby_status_code, &current->lobby_status_code, sizeof(update->lobby_status_code));
	}

	// Send only the progress fields for the current stage of matchmaking.
	if (!previous || memcmp(&current->progress, &previous->progress, sizeof(current->progress)))
	{
		update->has_matchmaking_progress_byte = true;
		update->progress.kind = current->progress.kind;
		update->progress.remaining_gather_time = 0;
		update->progress.remaining_start_time = 0;
		update->progress.search_step = 0;
		update->progress.valid_result_count = 0;
		update->progress.maximum_search_step = 0;
		update->progress.public_player_count = 0;
		if (update->progress.kind == _matchmaking_progress_searching)
		{
			update->progress.search_step = current->progress.search_step;
			update->progress.valid_result_count = current->progress.valid_result_count;
			update->progress.maximum_search_step = current->progress.maximum_search_step;
			update->progress.public_player_count = current->progress.public_player_count;
		}
		else if (update->progress.kind == _matchmaking_progress_gathering)
			memcpy(&update->progress.remaining_gather_time, &current->progress.remaining_gather_time,
				sizeof(update->progress.remaining_gather_time));
		else if (update->progress.kind == _matchmaking_progress_waiting_to_start)
			memcpy(&update->progress.remaining_start_time, &current->progress.remaining_start_time,
				sizeof(update->progress.remaining_start_time));
	}

	// Report changes to the roster summary and online round ID, including removals.
	if (!previous || current->has_roster_summary != previous->has_roster_summary ||
		memcmp(current->roster_summary, previous->roster_summary, sizeof(current->roster_summary)))
	{
		update->has_summary_update_byte = true;
		update->has_roster_summary_byte = current->has_roster_summary;
		memcpy(update->roster_summary, current->roster_summary, sizeof(update->roster_summary));
	}
	if (!previous || current->has_round_id != previous->has_round_id ||
		memcmp(current->round_id, previous->round_id, sizeof(current->round_id)))
	{
		update->has_round_update_byte = true;
		update->has_round_id_byte = current->has_round_id;
		memcpy(update->round_id, current->round_id, sizeof(update->round_id));
	}

	// One update flag covers the campaign ID, map ID and path. The seed and rules can change independently.
	if (!previous || (current->campaign_id != previous->campaign_id || current->map_id != previous->map_id) ||
		strncmp(current->scenario_path, previous->scenario_path, sizeof(current->scenario_path)))
	{
		update->has_map_update_byte = true;
		memcpy(&update->campaign_id, &current->campaign_id, sizeof(update->campaign_id) + sizeof(update->map_id));
		char *scenario_path = update->scenario_text;
		strncpy(scenario_path, current->scenario_path, sizeof(update->scenario_text));
		scenario_path[sizeof(update->scenario_text) - 1] = 0;
	}
	if (!previous || (current->game_id_low != previous->game_id_low || current->game_id_high != previous->game_id_high))
	{
		update->has_game_id_byte = true;
		memcpy(update->game_id, &current->game_id_low, sizeof(update->game_id));
	}
	if (!previous || memcmp(&current->initial_random_state,
		&previous->initial_random_state, sizeof(current->initial_random_state)))
	{
		update->has_initial_random_state_byte = true;
		memcpy(&update->initial_random_state, &current->initial_random_state, sizeof(update->initial_random_state));
	}
	if (!previous || memcmp(&current->simulation_kind, &previous->simulation_kind, sizeof(current->simulation_kind)))
	{
		update->has_simulation_kind_byte = true;
		memcpy(&update->simulation_kind, &current->simulation_kind, sizeof(update->simulation_kind));
	}
	if (!previous || memcmp(current->multiplayer_rules, previous->multiplayer_rules, sizeof(current->multiplayer_rules)))
	{
		update->has_multiplayer_rules_byte = true;
		memcpy(update->multiplayer_rules, current->multiplayer_rules, sizeof(update->multiplayer_rules));
	}
	if (!previous || wcsncmp(current->replicated_name, previous->replicated_name, NUMBEROF(current->replicated_name)))
	{
		update->has_name_byte = true;
		wchar_t *updated_name = update->name_text;
		wcsncpy(updated_name, current->replicated_name, NUMBEROF(update->name_text) - 1);
		updated_name[NUMBEROF(update->name_text) - 1] = 0;
	}

	// Send the game roster or clear it. The roster keeps entries for players who have left.
	if (!previous || current->has_game_roster != previous->has_game_roster ||
		memcmp(current->game_machines, previous->game_machines, sizeof(current->game_machines)) ||
		memcmp(current->game_players, previous->game_players, sizeof(current->game_players)))
	{
		update->has_roster_update_byte = true;
		update->has_game_roster_byte = current->has_game_roster;
		memcpy(update->game_machines, current->game_machines, sizeof(update->game_machines));
		memcpy(update->game_players, current->game_players, sizeof(update->game_players));
	}

	// The original keeps the previous settings in a second register from here on.
	const s_session_parameters_snapshot *baseline = previous;
	if (!baseline || memcmp(&current->leader_is_editing, &baseline->leader_is_editing, sizeof(current->leader_is_editing)))
	{
		update->has_editing_status_byte = true;
		memcpy(&update->leader_is_editing_byte, &current->leader_is_editing, sizeof(update->leader_is_editing_byte));
	}
	if (!baseline || memcmp(&current->selected_difficulty,
		&baseline->selected_difficulty, sizeof(current->selected_difficulty)))
	{
		update->has_difficulty_update_byte = true;
		memcpy(&update->selected_difficulty_bits, &current->selected_difficulty, sizeof(update->selected_difficulty_bits));
	}

	// Changing who delayed the start also requires a countdown update.
	if (!baseline || current->is_countdown_active != baseline->is_countdown_active ||
		(current->countdown_time != baseline->countdown_time || current->countdown_mode != baseline->countdown_mode ||
		current->countdown_time_at_delay != baseline->countdown_time_at_delay ||
		memcmp(current->delaying_player_id, baseline->delaying_player_id, sizeof(current->delaying_player_id))))
	{
		update->has_countdown_update_byte = true;
		update->is_countdown_active_byte = current->is_countdown_active;
		update->countdown_time = current->countdown_time;
		update->countdown_mode = current->countdown_mode;
		update->countdown_time_at_delay = current->countdown_time_at_delay;
		memcpy(update->delaying_player_id, current->delaying_player_id, sizeof(update->delaying_player_id));
	}

	// Update or clear the join destination and voice relay independently. NONE clears the relay.
	if (!baseline || current->has_join_destination != baseline->has_join_destination ||
		memcmp(current->join_destination, baseline->join_destination, sizeof(current->join_destination)))
	{
		update->has_destination_update_byte = true;
		update->has_join_destination_byte = current->has_join_destination;
		memcpy(update->join_destination_bytes, current->join_destination, sizeof(update->join_destination_bytes));
	}
	if (!baseline || memcmp(&current->voice_relay_index, &baseline->voice_relay_index, sizeof(current->voice_relay_index)))
	{
		update->has_voice_relay_update_byte = true;
		memcpy(&update->voice_relay_index, &current->voice_relay_index, sizeof(update->voice_relay_index));
	}
}

/* The sender's proposal in network_session_handle_election, a copy in a byte array to match the original's code. */
#define PROPOSED_MAP ((s_session_peer_map *)proposal)

#pragma inline_depth(0)
// Handles a host election proposal and returns true if the dispatcher should skip the refusal.
// This machine can compare the sender's peer map with its own, restore contact as host or ignore the proposal.
// The message is an s_network_message_election. The caller sets has_host_identity to false first.
// On false the dispatcher sends the reason and, for some refusals, the identity of the recognized host.
// The call order and the separate result flags match the original's code.
// @retail 0x5e7f0
bool __stdcall network_session_handle_election(c_network_game_session *session,
	const s_network_address_and_port *address, const void *message,
	long *refusal_reason, bool *has_host_identity, s_session_member_identity *host_identity_out)
{
	long sender = network_session_find_member_by_address(session, address);
	long state = session->state;
	bool result = false;
	bool compare_proposals = false;
	bool reestablish_host = false;
	bool suppress_refusal = false;

	// The session state determines whether this machine can vote.
	if (state == _network_session_state_none || state == _network_session_state_disconnected)
	{
		*refusal_reason = _election_refusal_no_session;
	}
	else if (state == _network_session_state_election)
	{
		compare_proposals = true;
	}
	else
	{
		bool outside_live_session = state <= _network_session_state_leaving_join || state > _network_session_state_host_transition;
		if (outside_live_session)
		{
			*refusal_reason = _election_refusal_joining;
		}
		else if (network_session_has_begun_leaving(session) && !session->is_session_host())
		{
			*refusal_reason = _election_refusal_leaving;
		}
		else if (state == _network_session_state_host_transition)
		{
			suppress_refusal = true;
			if (sender != NONE)
				reestablish_host = true;
		}
		else
		{
			// A host can restore contact. A peer first checks its host connection.
			long host_index = session->host_member_index;
			const s_session_member_identity *host_identity = &session->members[host_index].identity;
			s_network_session_member_state *host_state = &session->member_states[host_index];
			bool same_previous_host = memcmp(host_identity, &((const s_network_message_election *)message)->map.previous_host,
				sizeof(*host_identity)) == 0;
			if (session->is_session_host())
			{
				if (sender == NONE)
				{
					*refusal_reason = _election_refusal_unknown_to_host;
					*has_host_identity = true;
					*host_identity_out = *host_identity;
				}
				else
				{
					suppress_refusal = true;
					reestablish_host = true;
				}
			}
			else
			{
				long owner = session->owner_index;
				// If the host connection is responsive, refuse the election and name our host.
				if (network_observer_channel_is_responsive(session->observer, owner, host_state->channel_index))
				{
					if (same_previous_host)
					{
						*refusal_reason = _election_refusal_host_responds;
						*has_host_identity = true;
						*host_identity_out = *host_identity;
					}
					else
					{
						*refusal_reason = _election_refusal_other_host;
						*has_host_identity = true;
						*host_identity_out = *host_identity;
					}
				}
				else if (session->membership_version == NONE)
				{
					*refusal_reason = _election_refusal_no_roster;
				}
				else if (session->observer->channels[host_state->channel_index].state ==
					_network_observer_channel_state_established && !same_previous_host)
				{
					suppress_refusal = true;
				}
				else
				{
					compare_proposals = true;
				}
			}
		}
	}

	// A new election starts with this machine's proposal.
	if (compare_proposals)
	{
		// On the console a stranger's proposal starts one too. It gets its refusal all the same.
		if (session->state != _network_session_state_election PORT_AND(sender != NONE))
			network_session_enter_state_election(session);
		if (sender == NONE || sender == session->local_member_index)
		{
			*refusal_reason = _election_refusal_unknown_sender;
		}
		else
		{
			// The message shows that the two machines reach each other. A peer map records
			// this if either one is its proposed host.
			byte proposal[sizeof(s_session_peer_map)];
			s_session_member_identity *sender_identity = &session->members[sender].identity;
			s_session_member_identity *local_identity = &session->members[session->local_member_index].identity;
			memcpy(proposal, &((const s_network_message_election *)message)->map, sizeof(proposal));
			bool prefer_proposal = false;
			bool same_candidate = false;
			session_peer_map_update_reachable(local_identity, PROPOSED_MAP, sender_identity);
			s_network_session_election_data *election = &session->election;
			s_session_peer_map *map = &election->map;
			session_peer_map_update_reachable(local_identity, map, sender_identity);
			long candidate_index = network_session_find_member(session,
				&PROPOSED_MAP->proposed_host);
			long proposed_version = PROPOSED_MAP->membership_version;
			long current_version = election->map.membership_version;
			bool invalid_candidate = false;

			// A known candidate with a newer roster takes priority. For the same version,
			// more reachable machines win, then higher bandwidth, then a lower member index.
			if (proposed_version > current_version)
			{
				if (candidate_index != NONE)
					prefer_proposal = true;
			}
			else if (proposed_version == current_version)
			{
				// At equal versions, the proposed host's index must match our local roster.
				if (candidate_index == NONE || candidate_index != PROPOSED_MAP->host_member_index)
				{
					dword bit = 1 << sender;
					election->participating_member_mask &= ~bit;
					election->failed_member_mask |= bit;
					*refusal_reason = _election_refusal_other_candidate;
					invalid_candidate = true;
				}
				else if (candidate_index == election->map.host_member_index)
					same_candidate = true;
				else
				{
					long current_reach = count_bits(map->reachable_mask);
					long proposed_reach = count_bits(PROPOSED_MAP->reachable_mask);
					if (proposed_reach > current_reach)
						prefer_proposal = true;
					else if (proposed_reach == current_reach)
					{
						if (PROPOSED_MAP->host_bandwidth_estimate > election->map.host_bandwidth_estimate)
							prefer_proposal = true;
						else if (PROPOSED_MAP->host_bandwidth_estimate ==
							election->map.host_bandwidth_estimate &&
							PROPOSED_MAP->host_member_index < election->map.host_member_index)
							prefer_proposal = true;
					}
				}
			}

			// Even a weaker proposal proves that the sender is still participating.
			if (!invalid_candidate)
			{
				dword bit = 1 << sender;
				election->participating_member_mask |= bit;
				election->failed_member_mask &= ~bit;
				// The sender's reply time is read inline to match the original's code.
				// The stability timer below uses an out-of-line call.
				election->answer_times[sender] = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();

				// A matching vote or a better proposal can restart the stability timer.
				if (same_candidate)
				{
					if (session_peer_map_set_agreement(map, sender_identity, true))
						election->selection_time = network_clock_now();
				}
				else if (prefer_proposal)
				{
					memcpy(&election->map, proposal, sizeof(proposal));
					election->selected_host_index = candidate_index;
					election->selection_time = network_clock_now();
					session_peer_map_set_agreement(map, local_identity, true);
				}
				result = true;
			}

			// The sender's earlier vote is canceled unless its proposal agrees or was adopted.
			// An older proposal cancels it even if it names the same host.
			if (!same_candidate && !prefer_proposal)
			{
				if (session_peer_map_set_agreement(map, sender_identity, false))
					election->selection_time = network_clock_now();
			}
		}
	}

	// Try to announce the host and schedule a full roster and settings update when contact resumes.
	if (reestablish_host)
	{
		s_session_id id = { session->session_id_low, session->session_id_high };
		if (session->member_states[sender].has_channel)
		{
			if (session->observer->channels[session->member_states[sender].channel_index].state ==
				_network_observer_channel_state_established)
				network_observer_send_message(session->observer, session->owner_index,
					session->member_states[sender].channel_index, false,
					_network_message_type_host_reestablish, sizeof(id), &id);
			network_observer_send_message(session->observer, session->owner_index,
				session->member_states[sender].channel_index, true, _network_message_type_host_reestablish, sizeof(id), &id);
		}
		session->member_states[sender].last_membership_version = NONE;
		session->member_states[sender].last_parameters_version = NONE;
		session->member_states[sender].needs_reestablishment = true;
		if (session->state == _network_session_state_host_handoff)
			network_session_remove_host_candidate(session, sender);
	}

	// Some states ignore the election without sending a refusal.
	if (!result)
	{
		if (suppress_refusal)
		{
			result = true;
		}
		else
		{
			/* The empty branch matches the original's code. */
			do
			{
			} while (false);
		}
	}
	return result;
}
#pragma inline_depth()
#undef PROPOSED_MAP

// Installs the host's settings on a peer and returns true on success. The peer tries to confirm the session mode
// if asked, even if the mode stays the same.
// An invalid update has the same effect as losing the host.
// @retail 0x5d9e0
bool __stdcall network_session_handle_parameters_update(c_network_game_session *session, const void *message)
{
	const s_message_parameters_update *update = (const s_message_parameters_update *)message;
	byte parameters[sizeof(s_session_parameters_snapshot)];
	bool result = network_session_merge_parameters_update(session, (const byte *)message, parameters);
	if (result)
	{
		memcpy(&session->parameters_version, parameters, sizeof(parameters));
		if (update->has_mode_update_byte && update->requires_mode_acknowledgement_byte)
		{
			s_network_message_mode_acknowledge reply;
			memset(&reply, 0, sizeof(reply));
			reply.session_id.low = session->session_id_low;
			reply.session_id.high = session->session_id_high;
			reply.mode = session->session_mode;
			reply.mode_count = session->mode_change_count;
			network_session_send_to_member(session, session->host_member_index, _send_on_channel,
				_network_message_type_mode_acknowledge, sizeof(reply), &reply);
		}
	}
	else
		network_session_host_lost(session);
	return result;
}

// Sends the roster to peers whose recorded version is out of date. If that version matches
// the saved roster, the host sends only the changes. Otherwise it sends the full roster.
// A peer waits while its channel is not established or it still has to reestablish contact.
// During a host transition the host saves the roster but defers sending.
// @retail 0x62640
void network_session_send_membership_updates(c_network_game_session *session)
{
	dword delta_mask = 0;
	dword full_mask = 0;
	byte delta[sizeof(s_membership_update)];
	byte full[sizeof(s_membership_update)];

	// Group peers by recorded roster version. Busy channels must wait.
	for (long i = 0; i < session->member_count; i++)
	{
		s_network_session_member_state *state = &session->member_states[i];
		if (state->has_channel && !state->needs_reestablishment &&
			session->observer->channels[state->channel_index].state == _network_observer_channel_state_established &&
			state->last_membership_version != session->membership_version)
		{
			long channel = state->channel_index;
			s_network_observer *observer = session->observer;
			long last_version = state->last_membership_version;
			long owner = session->owner_index;
			if (network_observer_channel_must_wait(observer, owner, channel, _network_message_type_membership_update))
				network_observer_mark_message(observer, owner, channel, _network_message_type_membership_update);
			else if (session->state != _network_session_state_host_transition)
			{
				if (last_version != NONE && last_version == session->baseline_membership_version)
					delta_mask |= 1 << i;
				else
					full_mask |= 1 << i;
			}
		}
	}

	// Build each message once for all peers that need it.
	if (full_mask)
		network_session_build_membership_update(session, (const byte *)&session->membership_version, 0, full);
	if (delta_mask)
		network_session_build_membership_update(session, (const byte *)&session->membership_version,
			(const byte *)&session->baseline_membership_version, delta);

	// Record each version before sending. Save the roster even if nothing goes out.
	for (long j = 0; j < session->member_count; j++)
	{
		s_network_session_member_state *state = &session->member_states[j];
		byte *message;
		if (delta_mask & (1 << j))
			message = delta;
		else if (full_mask & (1 << j))
			message = full;
		else
			continue;
		state->last_membership_version = session->membership_version;
		network_session_send_to_member(session, j, _send_on_channel,
			_network_message_type_membership_update, sizeof(s_membership_update), message);
	}
	memcpy(&session->baseline_membership_version, &session->membership_version, sizeof(s_network_session_membership));
}

// Sends the settings to peers whose recorded version is out of date, independently of the roster.
// Only peers with a recorded version matching the saved settings get changes alone.
// A peer waits while its channel is not established or it still has to reestablish contact.
// During a host transition the host saves the settings but defers sending.
// @retail 0x627e0
void network_session_send_parameters_updates(c_network_game_session *session)
{
	dword delta_mask = 0;
	dword full_mask = 0;
	byte delta[sizeof(s_message_parameters_update)];
	byte full[sizeof(s_message_parameters_update)];

	// Group peers by recorded settings version. Busy channels must wait.
	for (long i = 0; i < session->member_count; i++)
	{
		s_network_session_member_state *state = &session->member_states[i];
		if (state->has_channel && !state->needs_reestablishment &&
			session->observer->channels[state->channel_index].state == _network_observer_channel_state_established &&
			state->last_parameters_version != session->parameters_version)
		{
			long channel = state->channel_index;
			s_network_observer *observer = session->observer;
			long last_version = state->last_parameters_version;
			long owner = session->owner_index;
			if (network_observer_channel_must_wait(observer, owner, channel, _network_message_type_parameters_update))
				network_observer_mark_message(observer, owner, channel, _network_message_type_parameters_update);
			else if (session->state != _network_session_state_host_transition)
			{
				if (last_version != NONE && last_version == session->baseline_parameters_version)
					delta_mask |= 1 << i;
				else
					full_mask |= 1 << i;
			}
		}
	}

	// Build each message once for all peers that need it.
	if (full_mask)
		network_session_build_parameters_update(session, (const byte *)&session->parameters_version, NULL, full);
	if (delta_mask)
		network_session_build_parameters_update(session, (const byte *)&session->parameters_version,
			(const byte *)&session->baseline_parameters_version, delta);

	// Record each version before sending. Save the settings even if nothing goes out.
	for (long j = 0; j < session->member_count; j++)
	{
		s_network_session_member_state *state = &session->member_states[j];
		byte *message;
		if (delta_mask & (1 << j))
			message = delta;
		else if (full_mask & (1 << j))
			message = full;
		else
			continue;
		state->last_parameters_version = session->parameters_version;
		network_session_send_to_member(session, j, _send_on_channel,
			_network_message_type_parameters_update, sizeof(s_message_parameters_update), message);
	}
	memcpy(&session->baseline_parameters_version, &session->parameters_version, sizeof(s_session_parameters_snapshot));
}

// Returns true once the new host has waited long enough for the peers to confirm it.
PRIVATE __forceinline bool session_transition_has_timed_out(s_network_session_transition_data *transition)
{
	long start_time = transition->start_time;
	return network_session_time_now() - start_time >= g_network_configuration.host_transition_time;
}

// Advances this machine's takeover until all peers are ready or leaving, or time runs out.
// It drops departing and unready peers, then tries to send the roster and settings.
// It may then leave or look for a better host.
// @retail 0x61e00
void network_session_update_host_transition(c_network_game_session *session)
{
	network_session_send_host_reestablish(session);
	s_network_session_transition_data *transition = &session->transition;
	if ((transition->ready_mask | transition->leaving_mask) == (1u << session->member_count) - 1 ||
		session_transition_has_timed_out(transition))
	{
		bool leave = transition->is_leaving;
		bool find_better_host = transition->should_find_better_host;
		dword remove_mask = (((1u << session->member_count) - 1) & ~transition->ready_mask) | transition->leaving_mask;
		network_session_enter_state_hosting(session);
		if (remove_mask)
		{
			for (long i = session->member_count - 1; i >= 0; i--)
				if (i != session->local_member_index && (remove_mask & (1 << i)))
					network_session_disband_member(session, i);
		}
		network_session_send_membership_updates(session);
		network_session_send_parameters_updates(session);
		if (leave)
			session->leave(false);
		else if (find_better_host)
			network_session_begin_host_handoff(session, false, NONE);
	}
}

// Applies the host's roster update and returns true if the roster and channel changes pass all checks.
// Channels follow their machines. A partial update also moves existing players with their machines.
// A wrong base version counts as a lost host. A bad roster or failure to attach a channel closes the session.
// @retail 0x5cb80
bool __stdcall network_session_handle_membership_update(c_network_game_session *session, const void *message)
{
	const s_membership_update *update = (const s_membership_update *)message;
	bool result = update->base_version == NONE || update->base_version == session->membership_version;
	if (result)
	{
		// Save the old roster and channels before any slot changes hands.
		s_network_session_membership previous;
		memcpy(&previous, &session->membership_version, sizeof(previous));
		s_network_session_member_state previous_states[MAXIMUM_PLAYERS_PER_SESSION];
		memcpy(previous_states, session->member_states, sizeof(previous_states));
		session->membership_version = update->update_version;
		session->membership_change_count++;

		// The bits of removed_mask and retained_mask are old slots, those of added_mask and moved_mask new ones.
		// A retained member keeps its slot.
		dword added_mask = 0;
		dword moved_mask = 0;
		dword removed_mask = 0;
		dword retained_mask = 0;
		long old_to_new[MAXIMUM_PLAYERS_PER_SESSION];
		memset(old_to_new, NONE, sizeof(old_to_new));
		if (update->base_version != NONE)
			for (long member_index = 0; member_index < session->member_count; member_index++)
				old_to_new[member_index] = member_index;
		long i;
		long change_count = update->member_change_count;

		// Map old slots to new ones first so an arriving machine can reuse a vacated slot.
		for (i = 0; result && i < change_count; i++)
		{
			const s_membership_member_change *change = &update->member_changes[i];
			if (change->previous_member_index == NONE)
			{
				if (change->new_member_index < 0 ||
					change->new_member_index >= MAXIMUM_PLAYERS_PER_SESSION || !change->has_property_update)
				{
					result = false;
					break;
				}
			}
			else if (change->new_member_index == NONE)
			{
				if (update->base_version == NONE || change->previous_member_index < 0 ||
					change->previous_member_index >= previous.member_count ||
					change->has_property_update || memcmp(&previous.members[change->previous_member_index].identity,
						change->machine_identity, sizeof(change->machine_identity)) ||
					old_to_new[change->previous_member_index] != change->previous_member_index)
				{
					result = false;
					break;
				}
				old_to_new[change->previous_member_index] = NONE;
			}
			else
			{
				if (update->base_version == NONE || change->previous_member_index < 0 ||
					change->previous_member_index >= previous.member_count ||
					change->new_member_index < 0 || change->new_member_index >= MAXIMUM_PLAYERS_PER_SESSION ||
					memcmp(&previous.members[change->previous_member_index].identity,
						change->machine_identity, sizeof(change->machine_identity)) ||
					old_to_new[change->previous_member_index] != change->previous_member_index)
				{
					result = false;
					break;
				}
				old_to_new[change->previous_member_index] = change->new_member_index;
			}
		}

		// Then add, remove and move the members' records.
		if (result)
		{
			// Apply changes against the saved roster so moves cannot overwrite their sources.
			if (update->base_version != NONE)
				retained_mask = (1 << previous.member_count) - 1;
			for (i = 0; result && i < update->member_change_count; i++)
			{
				const s_membership_member_change *change = &update->member_changes[i];
				bool valid = false;
				if (change->previous_member_index == NONE)
				{
					if (change->new_member_index >= 0 &&
						change->new_member_index < MAXIMUM_PLAYERS_PER_SESSION && change->has_property_update)
					{
						s_session_member *updated_member = &session->members[change->new_member_index];

						// A new machine cannot claim a slot mapped to an existing member.
						bool occupied = false;
						if (update->base_version != NONE)
							for (long j = 0; j < previous.member_count; j++)
								if (old_to_new[j] == change->new_member_index)
									occupied = true;
						if (!occupied)
						{
							memset(updated_member, 0, sizeof(*updated_member));
							updated_member->properties_valid = change->has_valid_properties;
							memcpy(&updated_member->identity, change->machine_identity, sizeof(change->machine_identity));
							memset(updated_member->player_indices, NONE, sizeof(updated_member->player_indices));
							session_member_properties_apply_update(&updated_member->properties, &change->properties);
							added_mask |= 1 << change->new_member_index;
							valid = true;
						}
					}
				}
				else if (change->new_member_index == NONE)
				{
					if (update->base_version != NONE && change->previous_member_index >= 0 &&
						change->previous_member_index < previous.member_count &&
						!change->has_property_update && !memcmp(&previous.members[change->previous_member_index].identity,
							change->machine_identity, sizeof(change->machine_identity)))
					{
						removed_mask |= 1 << change->previous_member_index;
						retained_mask &= ~(1 << change->previous_member_index);
						valid = true;
					}
				}
				else
				{
					if (update->base_version != NONE && change->previous_member_index >= 0 &&
						change->previous_member_index < previous.member_count &&
						change->new_member_index >= 0 && change->new_member_index < MAXIMUM_PLAYERS_PER_SESSION)
					{
						// A moving member keeps each property group the host omits.
						const s_session_member *previous_member = &previous.members[change->previous_member_index];
						if (!memcmp(&previous_member->identity, change->machine_identity, sizeof(change->machine_identity)))
						{
							s_session_member *updated_member = &session->members[change->new_member_index];
							if (change->previous_member_index != change->new_member_index)
								*updated_member = *previous_member;
							if (change->has_property_update)
							{
								updated_member->properties_valid = change->has_valid_properties;
								session_member_properties_apply_update(&updated_member->properties, &change->properties);
							}
							if (change->previous_member_index != change->new_member_index)
							{
								old_to_new[change->previous_member_index] = change->new_member_index;
								moved_mask |= 1 << change->new_member_index;
								retained_mask &= ~(1 << change->previous_member_index);
							}
							valid = change->has_property_update || change->previous_member_index != change->new_member_index;
						}
					}
				}
				if (!valid)
				{
					result = false;
					break;
				}
			}
		}

		// Count the members, and find those of the old roster that a full update leaves out.
		if (result)
		{
			// Member indices must stay consecutive from zero even after a partial update.
			if (update->base_version == NONE)
			{
				change_count = update->member_change_count;
				if (added_mask == (dword)((1 << change_count) - 1))
				{
					// On a full update, match existing machines by identity to keep their channels.
					session->member_count = change_count;
					for (long previous_index = 0; previous_index < previous.member_count; previous_index++)
					{
						for (long j = 0; j < session->member_count; j++)
							if (!memcmp(&previous.members[previous_index].identity,
								&session->members[j].identity, sizeof(session->members[j].identity)))
								old_to_new[previous_index] = j;
						if (old_to_new[previous_index] == NONE)
							removed_mask |= 1 << previous_index;
					}
				}
				else
					result = false;
			}
			else
			{
				// A gap followed by another occupied slot makes a partial update invalid.
				dword occupied_mask = retained_mask | moved_mask | added_mask;
				long first_free = NONE;
				for (long member_index = 0; member_index < MAXIMUM_PLAYERS_PER_SESSION; member_index++)
				{
					if (occupied_mask & (1 << member_index))
					{
						if (first_free != NONE)
						{
							result = false;
							break;
						}
					}
					else if (first_free == NONE)
						first_free = member_index;
				}
				if (first_free == NONE)
					first_free = MAXIMUM_PLAYERS_PER_SESSION;
				session->member_count = first_free;
			}
		}

		if (result)
		{
			// Channels and pending acknowledgements follow members to their new indices.
			long new_to_old[MAXIMUM_PLAYERS_PER_SESSION];
			memset(new_to_old, NONE, sizeof(new_to_old));
			for (long previous_index = 0; previous_index < previous.member_count; previous_index++)
				if (!(removed_mask & (1 << previous_index)))
					new_to_old[old_to_new[previous_index]] = previous_index;
			for (long previous_index = 0; previous_index < previous.member_count; previous_index++)
				if (removed_mask & (1 << previous_index))
					network_session_member_state_dispose(session, previous_index);

			// Keep the old channels and attach a channel for each newcomer.
			memset(session->member_states, 0, sizeof(session->member_states));
			for (long member_index = 0; member_index < session->member_count; member_index++)
			{
				long old_index = new_to_old[member_index];
				if (old_index != NONE)
					session->member_states[member_index] = previous_states[old_index];
				else
				{
					memset(&session->member_states[member_index], 0, sizeof(session->member_states[member_index]));
					long owner = session->owner_index;
					s_network_observer *observer = session->observer;
					// The identity holds the complete XNADDR, including the online address.
					long channel = network_observer_attach_channel(observer, owner,
						(const XNADDR *)&session->members[member_index].identity);
					if (channel != NONE)
						network_session_member_state_initialize(session, member_index, true, channel);
					else
						result = false;
				}
			}
		}

		if (result)
		{
			// The update must retain both the host and this machine.
			if (old_to_new[session->host_member_index] == NONE)
				result = false;
			else
				session->host_member_index = old_to_new[session->host_member_index];
			if (old_to_new[session->local_member_index] == NONE)
				result = false;
			else
				session->local_member_index = old_to_new[session->local_member_index];
			// Only a partial update carries existing players forward.
			if (update->base_version != NONE)
			{
				// Move existing players with their machines and drop players whose machine left.
				for (long player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
				{
					if (session->player_mask & (1 << player_index))
					{
						long new_member_index = old_to_new[session->players[player_index].member_index];
						if (new_member_index == NONE)
						{
							session->player_mask &= ~(1 << player_index);
							session->player_count--;
						}
						else
							session->players[player_index].member_index = new_member_index;
					}
				}
			}
		}

		if (result)
		{
			// A full roster must name a leader. A partial update that names none keeps the old leader index,
			// even if another machine now has that slot.
			if (update->base_version == NONE && !update->has_leader)
				result = false;
			else if (update->has_leader)
			{
				long leader_index = update->leader_index;
				if (leader_index < 0 || leader_index >= session->member_count)
					result = false;
				else
					session->leader_index = leader_index;
			}
		}

		// Apply player changes last because additions use the new member indices.
		if (result)
		{
			if (update->base_version == NONE)
			{
				// A full roster rebuilds both the player list and each machine's local slots.
				session->player_count = 0;
				session->player_mask = 0;
				for (long member_index = 0; member_index < session->member_count; member_index++)
				{
					memset(session->members[member_index].player_indices, NONE,
						sizeof(session->members[member_index].player_indices));
					session->members[member_index].player_count = 0;
				}
			}

			// Apply player changes in message order. An earlier removal can free a slot.
			// Each addition needs an unused identity and free slots in the session and on the machine.
			for (long change_index = 0; result && change_index < update->player_change_count; change_index++)
			{
				const s_membership_player_change *change = &update->player_changes[change_index];
				if (change->player_index < 0 || change->player_index >= MAXIMUM_PLAYERS_PER_SESSION)
					result = false;
				else
				{
					switch (change->kind)
					{
					case _membership_player_change_remove:
					{
						long player_index = change->player_index;
						if (session->player_mask & (1 << player_index))
							network_session_remove_player(session, player_index);
						else
							result = false;
						break;
					}
					case _membership_player_change_add:
					{
						long player_index = change->player_index;
						const XUID *id = (const XUID *)&change->user_identity;
						if ((session->player_mask & (1 << player_index)) || change->member_index < 0 ||
							change->member_index >= session->member_count ||
							change->local_user_index < 0 || change->local_user_index >= MAXIMUM_PLAYERS_PER_MACHINE ||
							session->members[change->member_index].player_indices[change->local_user_index] != NONE ||
							network_session_find_player(session, id) != NONE)
							result = false;
						else
							network_session_add_player(session, change->member_index,
								id, player_index, change->local_user_index);
						if (!result)
							break;
					}
					// As in the original, additions and updates copy zeroes for properties omitted from the message.
					case _membership_player_change_update:
					{
						long player_index = change->player_index;
						if (session->player_mask & (1 << player_index))
						{
							s_network_session_player *player = &session->players[player_index];
							player->controller_index = change->controller_index;
							memcpy(player->requested_properties, change->requested_properties,
								sizeof(player->requested_properties));
							memcpy(player->assigned_properties, change->assigned_properties,
								sizeof(player->assigned_properties));
							player->voice_flags = change->voice_flags;
						}
						else
							result = false;
						break;
					}
					default:
						result = false;
						break;
					}
				}
			}
		}

		if (!result)
		{
			// Closing with a membership error skips the normal leave exchange.
			session->has_membership_error = true;
			// The repeated result test matches the original's code.
			if (!result)
				network_session_close(session);
		}
	}
	else
		network_session_host_lost(session);
	return result;
}

// Runs the session for one tick unless it is closed or disconnected.
// It advances the session state before checking for lost channels. Peers keep their clocks in sync
// with the host, which expires reservations and sends roster and settings updates.
// @retail 0x5a090
void network_session_run_state(c_network_game_session *session)
{
	if (session->state != _network_session_state_none && session->state != _network_session_state_disconnected)
	{
		// Advance any pending join, departure or change of host.
		switch (session->state)
		{
		case _network_session_state_joining:
			network_session_update_joining(session);
			break;
		case _network_session_state_leaving_join:
			network_session_update_leaving_join_timeout(session);
			break;
		case _network_session_state_leaving:
			network_session_update_leaving_timeout(session);
			break;
		case _network_session_state_disbanding:
			network_session_close(session);
			break;
		case _network_session_state_host_handoff:
			network_session_update_host_handoff(session);
			break;
		case _network_session_state_host_transition:
			network_session_update_host_transition(session);
			break;
		case _network_session_state_election:
			network_session_update_election(session);
			break;
		}

		// During a host change or disbanding, the host skips the check for members with closed channels.
		if (session->is_session_host())
		{
			network_session_expire_reservations(session);
			if (session->state != _network_session_state_host_handoff && session->state != _network_session_state_disbanding &&
				session->state != _network_session_state_host_transition)
			{
				for (long i = 0; i < session->member_count; i++)
				{
					s_network_session_member_state *member = &session->member_states[i];
					if (member->has_channel &&
						session->observer->channels[member->channel_index].state == _network_observer_channel_state_closed)
						network_session_disband_member(session, i);
				}
			}
		}
		else
		{
			// A lost host may start an election or close the session.
			if (SESSION_STATE_IS_LIVE(session->state))
			{
				if (session->observer->channels[session->member_states[session->host_member_index].channel_index].state ==
					_network_observer_channel_state_closed)
					network_session_host_lost(session);
				if (SESSION_STATE_IS_LIVE(session->state))
					network_session_send_time_synchronize(session);
			}
		}

		// The surviving roster's channels are requested before the updates below. A takeover that finished
		// this tick has already tried to send its own.
		network_session_request_member_channels(session);
		if (session->is_session_host())
		{
			network_session_send_membership_updates(session);
			network_session_send_parameters_updates(session);
		}
	}
}
