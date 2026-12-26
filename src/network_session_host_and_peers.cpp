// @flags /O2 /Gr /arch:SSE
/* The host keeps the session roster and settings in sync as machines join and leave.
   Peers send requests over their channels and apply the host's updates. A host can hand
   the session to a successor, or the remaining peers can elect one if the host disappears. */

#include "session_parameters_update.h"
#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <time.h>
#include <math.h>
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

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

/* The listener of a session decides who can join and receives departure notices. */
class c_network_session_listener
{
public:
	virtual void join_requested(const s_network_address_and_port *address, const s_session_join_request *request);
	virtual void member_left(const s_session_id *id);
	virtual void session_closed();
	virtual bool player_can_join(const XUID *identity);
};

bool transport_security_register_key(long index, long local, bool host, const XNKID *kid, const XNKEY *key);
bool transport_security_resolve_address(const s_network_address_and_port *address, long local, long *index_out, XNKID *kid_out, XNKEY *key_out, XNADDR *xnaddr_out);

// The host keeps channels open to its members. Joining and established peers wait for the
// membership list and skip members whose properties have yet to arrive.
// @retail 0x62240
void network_session_request_member_channels(c_network_game_session *session)
{
	if (session->state)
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
					// Never read. The original keeps such a copy on its stack wherever a host test fails.
					volatile long unused = state;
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
	_send_on_channel,
	_send_to_address,       /* out of band, without the connection */
	_send_both_ways         /* to the address, and on the channel if it is established */
};

static inline long network_session_time_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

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

// @retail 0x5f760
long network_session_find_member(c_network_game_session *session, const s_session_member_identity *identity)
{
	long result = NONE;

	if (session->state && session->membership_version != NONE)
	{
		for (long i = 0; i < session->member_count; i++)
		{
			if (memcmp(identity, session->members[i].words, sizeof(*identity)) == 0)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// The machine address alone can match a returning member whose full identity has changed.
// @retail 0x5f6f0
long network_session_find_member_by_machine(c_network_game_session *session, const s_session_machine *address)
{
	long result = NONE;

	if (session->state && session->membership_version != NONE)
	{
		for (long i = 0; i < session->member_count; i++)
		{
			s_session_machine machine = session->members[i].identity.machine;
			if (memcmp(&machine, address, sizeof(machine)) == 0)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// @retail 0x5f890
long network_session_find_player(c_network_game_session *session, const XUID *identity)
{
	long result = NONE;

	if (session->state && session->membership_version != NONE)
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

// @retail 0x5f6a0
long network_session_find_member_by_address(c_network_game_session *session, const s_network_address_and_port *address)
{
	long result = NONE;

	if (session->state && session->has_session_key)
	{
		XNADDR xnaddr;
		if (transport_security_resolve_address(address, session->uses_local_addresses, 0, 0, 0, &xnaddr))
			result = network_session_find_member(session, (const s_session_member_identity *)&xnaddr);
	}
	return result;
}

// While joining, a peer can recognize the host's channel before the first membership update arrives.
// @retail 0x5f600
bool network_session_channel_is_host(c_network_game_session *session, long remote_index)
{
	bool result = false;

	if (session_state_is_live(session) || session->state == _network_session_state_joining)
	{
		if (!session->is_session_host())
		{
			long channel_index = network_observer_find_channel(session->observer, session->owner_index, remote_index);
			long member_index = network_session_find_member_by_channel(session, channel_index);
			if (member_index != NONE && member_index == session->host_member_index)
				result = true;
		}
	}
	return result;
}

// A new channel starts without a baseline for updates. A member joining during a mode change
// must acknowledge that change along with the other peers.
// @retail 0x5f900
void network_session_member_state_initialize(c_network_game_session *session, long member_index, bool connected, long channel_index)
{
	s_network_session_member_state *state = &session->member_states[member_index];
	memset(state, 0, sizeof(*state));
	state->is_initialized = true;
	state->has_channel = connected;
	state->channel_index = channel_index;
	state->last_membership_version = NONE;
	state->last_parameters_version = NONE;
	state->needs_reestablishment = false;
	if (connected && session->is_awaiting_mode_acks)
		state->owes_mode_ack = true;
	state->join_time = network_session_time_now();
}

PRIVATE __forceinline void network_observer_channel_remove_owner(s_network_observer_channel *channel, long owner_index)
{
	byte owner_bit = (byte)(1 << owner_index);
	byte owners = channel->owner_mask;
	owner_bit = ~owner_bit;
	channel->owner_mask = owners & owner_bit;
}

// Releasing this session's claim on a channel leaves any other owners in place.
// @retail 0x5f970
void network_session_member_state_dispose(c_network_game_session *session, long member_index)
{
	s_network_session_member_state *state = &session->member_states[member_index];

	if (session_state_is_live(session) && session->is_session_host() && state->has_channel && state->owes_mode_ack)
	{
		// Looks for another member that still owes one, and does nothing with the answer. The two bytes before
		// owes_mode_ack are is_initialized and has_channel.
		long i = 0;
		const byte *ack_flag = (const byte *)session->member_states + offsetof(s_network_session_member_state, owes_mode_ack);
		do
		{
			if (i != member_index && *(const bool *)(ack_flag - 2) && *(const bool *)(ack_flag - 1) && *ack_flag)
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

// The session stops answering connection quality probes before it gives up its identity.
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

// The observer uses the same session identity for all channels owned by this session.
// @retail 0x5fb00
void network_session_set_key(c_network_game_session *session, long local, const XNKID *kid, const XNKEY *key)
{
	session->has_session_key = true;
	*(XNKID *)&session->session_id_low = *kid;
	*(XNKEY *)session->session_key = *key;
	session->uses_local_addresses = local;
	network_observer_set_owner_key(session->observer, session->owner_index, session->key_index, session->session_key,
		(const s_session_id *)&session->session_id_low, local);
	if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
		XNetQosListen((XNKID *)&session->session_id_low, 0, 0, 0, XNET_QOS_LISTEN_ENABLE);
}

// The old key is released even if creation fails.
// @retail 0x5fa30
bool network_session_create_key(c_network_game_session *session, long local, long network_type)
{
	bool result = false;

	network_session_release_key(session);
	if (transport_security_create_key(local, session->key_index, network_type == _network_session_type_online))
	{
		s_xnet_registry_entry *entry = SESSION_KEY_ENTRY(session->key_index);
		if (entry->valid)
		{
			XNKID kid = entry->kid;
			XNKEY key = entry->key;
			network_session_set_key(session, local, &kid, &key);
			result = true;
		}
	}
	return result;
}

// @retail 0x5fac0
bool network_session_join_key(c_network_game_session *session, long network_type, const XNKID *kid, const XNKEY *key, long local)
{
	// Taking its address keeps the unused argument on the stack, as in the original.
	const long *network_type_reference = &network_type;
	long unused_network_type = *network_type_reference;
	(void)unused_network_type;
	network_session_release_key(session);
	if (transport_security_register_key(session->key_index, local, false, kid, key))
	{
		network_session_set_key(session, local, kid, key);
		return true;
	}
	return false;
}

static inline void wide_string_copy_bounded(wchar_t *dest, const wchar_t *source, long count)
{
	wcsncpy(dest, source, count - 1);
	dest[count - 1] = 0;
}

// A new machine starts with four empty slots. Its properties become valid when it reports them.
// @retail 0x5fbd0
void network_session_add_member(c_network_game_session *session, long member_index, const s_session_member_identity *identity,
	bool connected, long channel_index, const s_session_id *id)
{
	s_session_member *member = &session->members[member_index];
	session->member_count++;
	memset(member, 0, sizeof(*member));
	wide_string_copy_bounded(member->properties.name, L"", NUMBEROF(member->properties.name));
	wide_string_copy_bounded(member->properties.description, L"", NUMBEROF(member->properties.description));
	member->properties.map_load_status = _map_load_status_none;
	member->properties.map_load_percent = 0;
	memset(member->player_indices, NONE, sizeof(member->player_indices));
	member->properties.downstream_bandwidth = 0;
	member->properties.estimated_bandwidth = 0;
	member->properties.address_translation_mode = 0;
	for (long i = 0; i < k_matchmaking_hopper_count; i++)
		((long *)member->properties.hopper_map_status)[i] = _hopper_map_status_unknown;
	member->properties.online_round_status = _online_round_status_none;
	*(s_session_member_identity *)member->words = *identity;
	if (id)
		member->id = *id;
	network_session_member_state_initialize(session, member_index, connected, channel_index);
}

// @retail 0x62d20
void network_session_send_to_member(c_network_game_session *session, long member_index, long route, long message_type, long message_size, void *message)
{
	s_network_session_member_state *state = &session->member_states[member_index];

	if (state->has_channel)
	{
		if (route == _send_on_channel ||
			route == _send_both_ways && session->observer->channels[state->channel_index].state == _network_observer_channel_state_established)
			network_observer_send_message(session->observer, session->owner_index, state->channel_index, false, message_type, message_size, message);
		if (route == _send_to_address || route == _send_both_ways)
			network_observer_send_message(session->observer, session->owner_index, state->channel_index, true, message_type, message_size, message);
	}
}

// @retail 0x62da0
void network_session_send_to_members(c_network_game_session *session, long route, long message_type, long message_size, void *message)
{
	for (long i = 0; i < session->member_count; i++)
		network_session_send_to_member(session, i, route, message_type, message_size, message);
}

// @retail 0x5a2e0
void network_session_check_parameters_acknowledged(c_network_game_session *session)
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

// Removing a machine also removes its players. Later members move down one index,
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
		memmove(&session->member_states[member_index], &session->member_states[member_index + 1], following * sizeof(s_network_session_member_state));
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
	network_session_check_parameters_acknowledged(session);
}

// @retail 0x5fd10
void network_session_boot_member(c_network_game_session *session, long member_index)
{
	long state = session->state;
	if (state != _network_session_state_host_handoff && state != _network_session_state_disbanding &&
		state != _network_session_state_host_transition)
	{
		s_session_id message = *(s_session_id *)&session->session_id_low;
		network_session_send_to_member(session, member_index, _send_both_ways, _network_message_type_session_boot, sizeof(message), &message);
		network_session_remove_member(session, member_index);
	}
}

// @retail 0x5fda0
void network_session_disband_member(c_network_game_session *session, long member_index)
{
	s_session_id message = *(s_session_id *)&session->session_id_low;
	network_session_send_to_member(session, member_index, _send_both_ways, _network_message_type_session_disband, sizeof(message), &message);
	network_session_remove_member(session, member_index);
}

// The host records the old mode and waits for every member with a channel to confirm the new one.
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
		session->update_count++;
		if (!waiting && session->is_awaiting_mode_acks)
			session->is_awaiting_mode_acks = false;
	}
}

// The change count distinguishes a reply to this change from an old reply for the same mode.
// @retail 0x5a340
bool network_session_handle_mode_acknowledge(c_network_game_session *session, const s_network_message_mode_acknowledge *message, long remote_index)
{
	long channel_index = network_observer_find_channel(session->observer, session->owner_index, remote_index);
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
void network_session_host_leave(c_network_game_session *session, bool host, long peer_index);

// A departing peer cancels a pending join or asks the host to let it leave.
// A host normally looks for a successor first. An immediate departure can disband the session.
__declspec(noinline)
// @retail 0x5a400 standard
void c_network_game_session::leave(bool immediately)
{
	c_network_game_session *session = this;
	long state = session->state;

	if (state && !network_session_has_begun_leaving(session) && !session->has_membership_error)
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
				network_session_host_leave(session, true, NONE);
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
				network_session_send_to_members(session, _send_both_ways, _network_message_type_election_refuse, sizeof(message), &message);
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

// Closing releases the member channels and clears the live roster, game settings and reservations.
// @retail 0x5a520
void network_session_close(c_network_game_session *session)
{
	if (session->state)
	{
		network_session_leave(session, true);
		if (session->listener)
			session->listener->session_closed();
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
		memset(&session->update_count, 0, sizeof(s_session_parameters_snapshot));
		session->update_count = NONE;
		memset(session->reservations, 0, sizeof(session->reservations));
		session->state = _network_session_state_none;
	}
}

// @retail 0x5a600
s_session_id *network_session_get_id(c_network_game_session *session)
{
	s_session_id *result = 0;

	if (session->state && session->has_session_key)
		result = (s_session_id *)&session->session_id_low;
	return result;
}

// Each output is optional, so callers can also test whether the session has a key.
// @retail 0x5a620
bool network_session_get_key(c_network_game_session *session, s_session_id *id, byte *key, long *key_index, long *local)
{
	bool result = false;

	if (session->state && session->has_session_key)
	{
		if (id)
			*id = *(s_session_id *)&session->session_id_low;
		if (key)
			*(XNKEY *)key = *(XNKEY *)session->session_key;
		if (key_index)
			*key_index = session->key_index;
		if (local)
			*local = session->uses_local_addresses;
		result = true;
	}
	return result;
}

// @retail 0x5a6a0
bool network_session_channel_has_member(c_network_game_session *session, long channel_index)
{
	return network_session_find_member_by_channel_inline(session, channel_index) != NONE;
}

static __forceinline void network_session_send_to_host(c_network_game_session *session, long message_type, long message_size, void *message)
{
	s_network_session_member_state *state = &session->member_states[session->host_member_index];

	if (state->has_channel)
		network_observer_send_message(session->observer, session->owner_index, state->channel_index, false, message_type, message_size, message);
}

// Any member can ask to stop matchmaking. The host records the request for the party.
// @retail 0x5a6e0
bool network_session_request_matchmaking_stop(c_network_game_session *session)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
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

// The host updates its own roster entry directly. A peer sends its machine's properties to the host.
// @retail 0x5a790
bool network_session_set_local_properties(c_network_game_session *session, const s_session_parameters *properties)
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

// On the host, success means the slot has a player. A peer can still receive a refusal
// after it submits the request.
// @retail 0x5a880
bool network_session_player_add(c_network_game_session *session, long slot, const XUID *identity, long controller_index, const byte *properties, long voice_flags)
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
			message.identity[0] = ((const dword *)identity)[0];
			message.identity[1] = ((const dword *)identity)[1];
			message.identity[2] = ((const dword *)identity)[2];
			message.controller_index = controller_index;
			memcpy(message.properties, properties, sizeof(message.properties));
			message.voice_flags = voice_flags;
			network_session_send_to_host(session, _network_message_type_player_add, sizeof(message), &message);
			result = true;
		}
	}
	return result;
}

// The player requests these settings. The host keeps the properties it assigns separately.
// @retail 0x5a9c0
bool network_session_player_set_properties(c_network_game_session *session, const byte *properties, long slot, long volatile controller_index, long voice_flags)
{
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
			*(__int64 *)&message.session_id = *(__int64 *)source_id;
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

// A peer requests removal by local slot. Only the host checks that the slot is occupied.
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

// Only the current leader can pass leadership to another member. The host stays the same.
// @retail 0x5aba0 standard
bool __stdcall network_session_delegate_leader(c_network_game_session *session, const s_session_member_identity *identity)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		long member_index = network_session_find_member(session, *(const s_session_member_identity *const volatile *)&identity);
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

// Only the leader can request a boot, and it cannot target its own machine.
// @retail 0x5acc0 standard
bool __stdcall network_session_boot_machine(c_network_game_session *session, const s_session_member_identity *identity)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		long member_index = network_session_find_member(session, *(const s_session_member_identity *const volatile *)&identity);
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

// If the host is the target, it disconnects as booted.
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

// The host can take leadership without a request from the current leader.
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

// The host offers the session to one peer or, for NONE, considers all peers. It plans to stay either way.
// @retail 0x5aeb0
bool network_session_host_leave_to_peer(c_network_game_session *session, long peer_index)
{
	bool result = false;

	if (session->state == _network_session_state_hosting)
	{
		network_session_host_leave(session, false, peer_index);
		result = true;
	}
	return result;
}

// The host assigns settings separately from player requests and skips changes during handoff or disbanding.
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
				memcpy(session->players[player_index].assigned_properties, properties, sizeof(session->players[player_index].assigned_properties));
				session->membership_version++;
				session->membership_change_count++;
				result = true;
			}
		}
	}
	return result;
}

// This test covers disbanding and both stages of host handoff, even when the host plans to stay.
// @retail 0x5af50
bool network_session_is_leaving(c_network_game_session *session)
{
	long state = session->state;
	if (state == _network_session_state_host_handoff || state == _network_session_state_disbanding ||
		state == _network_session_state_host_transition)
		return true;
	return false;
}

// The session limits machines and players separately. The host checks reservations
// in network_session_players_fit after checking both limits.
// @retail 0x5af70
bool network_session_is_full(c_network_game_session *session, long peer_count, long player_count)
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

// The call to the reservation lookup stays separate to match the original's code.
#pragma inline_depth(0)
// Unfilled reservations reduce the room available. Unless ignore_reservations is set,
// the incoming players get credit for their own reserved places.
// @retail 0x5afc0
bool network_session_players_fit(c_network_game_session *session, long player_count, const XUID *identities, bool ignore_reservations)
{
	long own_reservation_count = 0;

	if (!ignore_reservations)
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

// @retail 0x5b150
long network_session_get_language(c_network_game_session *session)
{
	long result = get_current_language();
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->language;
	return result;
}

// @retail 0x5b180
long network_session_get_maximum_players(c_network_game_session *session)
{
	long result = MAXIMUM_PLAYERS_PER_SESSION;
	if (SESSION_STATE_IS_LIVE(session->state))
		result = session->max_player_count;
	return result;
}

// The caller gets a copy of the destination the party should join, if the host has supplied one.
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

static inline void parameters_request_initialize(c_network_game_session *session, s_network_message_parameters_request *request)
{
	memset(request, 0, sizeof(*request));
	request->session_id = *(s_session_id *)&session->session_id_low;
}

// The leader chooses the mode. When the leader is a peer, the host must apply the request
// before the rest of the session sees it.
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

// The leader selects the lobby mode independently of the session's current mode.
// @retail 0x5b2c0
bool network_session_parameters_set_lobby_mode(c_network_game_session *session, long lobby_mode)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
			session->lobby_mode = lobby_mode;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_lobby_mode = true;
			request.lobby_mode = lobby_mode;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

PRIVATE __forceinline bool network_session_request_game_end(c_network_game_session *session)
{
	bool result = true;
	if (session->is_session_host())
	{
		long old_version = session->update_count;
		session->is_end_requested = result;
		session->update_count = old_version + 1;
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

// The leader can request the end of the current game.
// @retail 0x5b3a0
bool network_session_parameters_request_end(c_network_game_session *session)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
		result = network_session_request_game_end(session);
	return result;
}

// The leader selects the matchmaking playlist by index.
// @retail 0x5b490
bool network_session_parameters_set_hopper_index(c_network_game_session *session, long hopper_index)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
			session->matchmaking_list_index = hopper_index;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_hopper = true;
			request.matchmaking_list_index = hopper_index;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// The leader can clear the lobby status. The supplied value is ignored.
// @retail 0x5b570
bool network_session_parameters_clear_lobby_status_code(c_network_game_session *session, long unused_value)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
			session->lobby_status_code = 0;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_lobby_status = true;
			request.lobby_status = 0;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// The leader can publish a validated matchmaking roster or pass a null summary to clear it.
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
				session->update_count++;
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

static inline char *string_copy_bounded(char *destination, const char *source, dword size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
	return destination;
}

// The leader selects a campaign ID, map ID and scenario path together.
// @retail 0x5b790
bool network_session_parameters_set_map_selection(c_network_game_session *session, long campaign_id, long map_id, const char *scenario_path)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->campaign_id = campaign_id;
			session->map_id = map_id;
			string_copy_bounded(session->scenario_path, scenario_path, sizeof(session->scenario_path));
			session->update_count++;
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

// The simulation kind determines which simulation mode each machine uses when the game starts.
// @retail 0x5b8e0
bool network_session_parameters_set_simulation_kind(c_network_game_session *session, long simulation_kind)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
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

struct s_session_game_variant
{
	long unknown00;
	byte unknown04[0x40];
	long game_type;
	byte unknown48[0x130 - 0x48];
};

// A missing ruleset or a game type of zero clears the multiplayer rules.
// @retail 0x5b9d0
bool network_session_parameters_set_game_variant(c_network_game_session *session, const s_session_game_variant *variant)
{
	s_session_game_variant rules;
	bool result = false;

	if (variant && variant->game_type)
		rules = *variant;
	else
		memset(&rules, 0, sizeof(rules));
	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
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

// The first byte tells the other members whether the leader is editing the settings.
// @retail 0x5bb20
bool network_session_parameters_set_leader_editing_flags(c_network_game_session *session, const byte *leader_edits)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->leader_is_editing[0] = *leader_edits;
			session->update_count++;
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

// A campaign difficulty of NONE selects multiplayer when the game starts.
// @retail 0x5bc10
bool network_session_parameters_set_campaign_difficulty(c_network_game_session *session, short difficulty)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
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

// The leader can set zero locally as host, but the host ignores zero in a peer's language request.
// @retail 0x5bd00
bool network_session_parameters_set_language(c_network_game_session *session, long language)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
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

// The leader chooses the privacy level the host checks when a machine asks to join.
// @retail 0x5bde0
bool network_session_parameters_set_privacy(c_network_game_session *session, long privacy)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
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

// Only a request credited to the leader can start or stop the countdown. Other members can delay it.
// The countdown is in seconds. A delay by a player records the player's identity.
// @retail 0x5df30
bool network_session_set_countdown(c_network_game_session *session, bool start, long countdown, long mode, long member_index, const long *delaying_player_id)
{
	bool apply = false;
	bool changed = false;

	if (member_index != session->leader_index)
		start = session->is_countdown_active;
	if (session->countdown_mode && session->delay_start_time > countdown)
	{
		session->countdown_mode = _countdown_delay_none;
		session->delay_start_time = NONE;
		memset(session->delaying_player_id, 0, sizeof(session->delaying_player_id));
		session->update_count++;
		changed = true;
	}
	if (mode && start && session->is_countdown_active)
		apply = true;
	if (session->is_countdown_active != start || session->countdown_time != countdown || session->countdown_mode != mode)
	{
		session->is_countdown_active = start;
		session->countdown_time = countdown;
		if (apply)
		{
			session->countdown_mode = mode;
			session->delay_start_time = countdown;
			if (mode == _countdown_delay_by_player)
			{
				memcpy(session->delaying_player_id, delaying_player_id, sizeof(session->delaying_player_id));
				session->update_count++;
				return true;
			}
		}
		else
		{
			session->countdown_mode = _countdown_delay_none;
			session->delay_start_time = NONE;
		}
		memset(session->delaying_player_id, 0, sizeof(session->delaying_player_id));
		session->update_count++;
		changed = true;
	}
	return changed;
}

// @retail 0x5bec0
bool network_session_stop_countdown(c_network_game_session *session)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			network_session_set_countdown(session, false, 0, _countdown_delay_none, session->leader_index, 0);
			result = true;
		}
	}
	return result;
}

// For a delay by a player, delaying_player_id points to the player's 12-byte identity.
// @retail 0x5bf10
bool network_session_start_countdown(c_network_game_session *session, bool start, long countdown, long mode, const long *delaying_player_id)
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
			message.mode = mode;
			if (mode == _countdown_delay_by_player)
			{
				message.delaying_player_id[0] = delaying_player_id[0];
				message.delaying_player_id[1] = delaying_player_id[1];
				message.delaying_player_id[2] = delaying_player_id[2];
			}
			network_session_send_to_host(session, _network_message_type_countdown_timer, sizeof(message), &message);
		}
		result = true;
	}
	return result;
}

// @retail 0x5c190
bool network_session_id_differs(c_network_game_session *session, const s_session_join_destination *destination)
{
	bool result = true;

	if (session->state && destination)
	{
		if (memcmp(destination->session_id, &session->session_id_low, sizeof(destination->session_id)) == 0)
			result = false;
	}
	return result;
}

// The leader can direct the party to another session or clear the destination with a null pointer.
// The current session cannot be its own destination.
// @retail 0x5c010
bool network_session_parameters_set_join_destination(c_network_game_session *session, const s_session_join_destination *destination)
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
					session->update_count++;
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

// A null ID clears the host's record of the online round.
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
			session->update_count++;
			result = true;
		}
	}
	return result;
}

// The host clears the previous stop request when setting up a matchmaking search.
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
				session->update_count++;
			}
			result = true;
		}
	}
	return result;
}

// The host advances the settings version only when the lobby status code changes.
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
				session->update_count++;
			}
			result = true;
		}
	}
	return result;
}

// The host publishes the progress of the search or the wait for more players.
// @retail 0x5c2e0
bool network_session_host_set_matchmaking_progress(c_network_game_session *session, const dword *progress)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			if (memcmp(progress, session->matchmaking_progress, sizeof(session->matchmaking_progress)) != 0)
			{
				memcpy(session->matchmaking_progress, progress, sizeof(session->matchmaking_progress));
				session->update_count++;
			}
			result = true;
		}
	}
	return result;
}

// The host can publish a valid roster summary or clear it with a null pointer even when another peer leads.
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
			session->update_count++;
			result = true;
		}
	}
	return result;
}

// The host can publish a different session as the join destination even when another member leads.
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
			session->update_count++;
			result = true;
		}
	}
	return result;
}

// The address checks stay separate to match the original's code.
#pragma inline_depth(0)
// A joining peer can recognize the host by its saved address before the membership list arrives.
// @retail 0x5f7c0
bool network_session_address_is_peer(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;

	if (network_session_channel_is_host_address(session, address))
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
			if (member_index != NONE && (long)member_index != session->local_member_index && member_index == session->host_member_index)
				result = true;
		}
	}
	return result;
}
#pragma inline_depth()

// The peer refreshes its clock offset periodically. A separate retry interval limits requests
// while the peer waits for the host's reply.
// @retail 0x62990
void network_session_send_time_synchronize(c_network_game_session *session)
{
	s_network_session_member_state *member = &session->member_states[session->host_member_index];
	if (session->observer->channels[member->channel_index].state == _network_observer_channel_state_established && !network_session_has_begun_leaving(session))
	{
		long last_reply = session->last_sync_reply_time;
		if (last_reply == NONE || network_session_time_now() - last_reply > g_network_configuration.clock_sync_refresh_time)
		{
			if (session->last_sync_request_time == NONE || network_clock_elapsed(session->last_sync_request_time) > g_network_configuration.clock_sync_retry_time)
			{
				s_network_message_time_synchronize message;
				memset(&message, 0, sizeof(message));
				message.type = _time_synchronize_request;
				message.session_id = *(s_session_id *)&session->session_id_low;
				memset(message.times, NONE, sizeof(message.times) / 2);
				memset(message.times + 2, NONE, sizeof(message.times) / 2);
				network_observer_send_message(session->observer, session->owner_index, member->channel_index, true,
					_network_message_type_time_synchronize, sizeof(message), &message);
				session->last_sync_request_time = network_session_time_now();
			}
		}
	}
}

// An established peer clears old refusals and starts a fresh clock exchange with the host.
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

// The host echoes the request. The peer averages the two time differences to estimate
// the offset between its clock and the host's session clock.
// @retail 0x5e030
bool __stdcall network_session_handle_time_synchronize(const s_session_id *message_data, c_network_game_session *session, const s_network_address_and_port *address)
{
	const s_network_message_time_synchronize *message = (const s_network_message_time_synchronize *)message_data;
	bool result = false;

	if (session_state_is_live(session) || session->state == _network_session_state_joining)
	{
		if (session->is_session_host())
		{
			long member_index = network_session_find_member_by_address(session, address);
			if (member_index != NONE && member_index != session->local_member_index && message->type == _time_synchronize_request && !network_session_has_begun_leaving(session))
			{
				s_network_message_time_synchronize reply = *message;
				reply.type = _time_synchronize_reply;
				network_message_of_band_queue(session->out_of_band_sender, (long)address, _network_message_type_time_synchronize, sizeof(reply), &reply);
				result = true;
			}
		}
		else if (network_session_address_is_peer(session, address) && message->type == _time_synchronize_reply)
		{
			const long &request_delay = message->times[2] - message->times[0];
			const long &reply_delay = message->times[3] - message->times[1];
			session->clock_offset_ticks = (request_delay + reply_delay) / 2;
			session->has_clock_offset = true;
			session->last_sync_reply_time = network_session_time_now();
			result = true;
		}
	}
	return result;
}

// Every player in the first session must also be in the second. The second may have extra players.
// @retail 0x5f810
bool network_session_players_match(c_network_game_session *session, c_network_game_session *other)
{
	bool result = false;
	if (session_state_is_live(other) && session_state_is_live(session))
	{
		result = true;
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if ((session->player_mask & (1 << i)) && network_session_find_player(other, (const XUID *)&session->players[i]) == NONE)
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

static inline s_network_session_joining_data *session_state_joining(c_network_game_session *session)
{
	return &session->joining;
}

PRIVATE __forceinline void address_length_minimum(short first, short second, short *shorter)
{
	if (first > second)
		*shorter = second;
	else
		*shorter = first;
}

PRIVATE __forceinline bool transport_addresses_equal(const s_network_address_and_port *first, const s_network_address_and_port *second)
{
	short length;
	address_length_minimum(first->address_length, second->address_length, &length);
	return first->address_length > 0 && first->address_length == second->address_length && memcmp(first, second, length) == 0;
}

// @retail 0x5c8f0
bool network_session_channel_is_host_address(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;

	if (session->state == _network_session_state_joining)
		result = transport_addresses_equal(address, &session->joining.host_address);
	return result;
}

// @retail 0x5c940
bool network_session_address_is_leaving_host(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;

	if (session->state == _network_session_state_leaving_join)
		result = transport_addresses_equal(address, &session->leaving_join.host_address);
	return result;
}

// A repeated request for the same player returns the existing index. A different player
// in that slot leaves before the host checks whether the replacement can join.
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
		(!session->listener || session->listener->player_can_join(identity)))
	{
		s_network_session_reservation *reservation;
		if (network_session_find_reservation(session, identity, &reservation) || network_session_get_open_slot_count(session) > 0)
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

// Canceling a join clears the partial membership but keeps the address and nonce for retries.
// @retail 0x61180
void network_session_leave_joining(c_network_game_session *session)
{
	s_network_session_leaving_join_data data;

	memset(&data, 0, sizeof(data));
	data.host_identity = session_state_joining(session)->host_identity;
	data.host_address = session_state_joining(session)->host_address;
	data.member_identity = session_state_joining(session)->request.member_identity;
	data.nonce[0] = session_state_joining(session)->request.nonce[0];
	data.nonce[1] = session_state_joining(session)->request.nonce[1];
	data.join_start_time = session_state_joining(session)->start_time;
	data.start_time = network_session_time_now();
	network_session_reset_refusals_and_clock(session);
	memset(&session->update_count, 0, sizeof(s_session_parameters_snapshot));
	session->update_count = NONE;
	memset(&session->membership_version, 0, sizeof(s_network_session_membership));
	session->membership_version = NONE;
	session->host_member_index = NONE;
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (session->member_states[i].is_initialized)
			network_session_member_state_dispose(session, i);
	}
	memset(&session->local_member_index, NONE, sizeof(session->local_member_index));
	network_session_enter_state_with_data(session, _network_session_state_leaving_join, &data, sizeof(data));
	network_session_update_leaving_join(session);
}

// An established peer sends its first leave request immediately.
// @retail 0x61330
void network_session_begin_leave(c_network_game_session *session)
{
	s_network_session_leaving_data data;

	memset(&data, 0, sizeof(data));
	data.start_time = network_session_time_now();
	data.last_request_time = NONE;
	network_session_enter_state_with_data(session, _network_session_state_leaving, &data, sizeof(data));
	network_session_update_leaving(session);
}

// The send call stays separate to match the original's code.
#pragma inline_depth(0)
// The host notifies its peers now and closes the session on the next tick.
// @retail 0x61450
void network_session_disband(c_network_game_session *session)
{
	s_session_id message = *(s_session_id *)&session->session_id_low;
	network_session_send_to_members(session, _send_both_ways, _network_message_type_session_disband, sizeof(message), &message);
	memset(session->state_data, 0, SESSION_STATE_DATA_SIZE);
	session->state = _network_session_state_disbanding;
}
#pragma inline_depth()

// A peer index of NONE lets the host consider every other member as a successor.
// A host with no peers can disband immediately if it wants to leave.
// @retail 0x614a0
void network_session_host_leave(c_network_game_session *session, bool leave, long peer_index)
{
	if (session->member_count > 1)
	{
		s_network_session_handoff_data data;
		memset(&data, 0, sizeof(data));
		data.is_leaving = leave;
		data.selected_host_index = NONE;
		data.search_start_time = network_session_time_now();
		if (peer_index == NONE)
			data.candidate_mask = ((1 << session->member_count) - 1) & ~(1 << session->local_member_index);
		else
			data.candidate_mask = 1 << peer_index;
		network_session_enter_state_with_data(session, _network_session_state_host_handoff, &data, sizeof(data));
	}
	else if (leave)
	{
		network_session_leave(session, true);
	}
}

static inline long network_session_time_since(long time)
{
	return network_session_time_now() - time;
}

// @retail 0x623e0
void network_session_update_leaving_join(c_network_game_session *session)
{
	s_network_session_leaving_join_data *data = &session->leaving_join;

	if (network_session_time_since(data->last_send_time) > g_network_configuration.join_abort_retry_time)
	{
		s_network_message_join_abort message;
		memset(&message, 0, sizeof(message));
		message.session_id = *(s_session_id *)&session->session_id_low;
		message.nonce[0] = data->nonce[0];
		message.nonce[1] = data->nonce[1];
		network_message_of_band_queue(session->out_of_band_sender, (long)&data->host_address, _network_message_type_join_abort, sizeof(message), &message);
		data->last_send_time = network_session_time_now();
	}
}

// @retail 0x62480
void network_session_update_leaving(c_network_game_session *session)
{
	s_network_session_leaving_data *data = &session->leaving;
	long last_request_time = data->last_request_time;

	if (last_request_time == NONE || network_session_time_since(last_request_time) > g_network_configuration.leave_request_retry_time)
	{
		s_session_id message = *(s_session_id *)&session->session_id_low;
		network_session_send_to_member(session, session->host_member_index, _send_both_ways, _network_message_type_leave_session, sizeof(message), &message);
		data->last_request_time = network_session_time_now();
	}
}

// @retail 0x618d0
void network_session_update_leaving_join_timeout(c_network_game_session *session)
{
	s_network_session_leaving_join_data *data = &session->leaving_join;

	if (network_session_time_since(data->start_time) > g_network_configuration.join_abort_wait_time)
		network_session_close(session);
	else
		network_session_update_leaving_join(session);
}

// @retail 0x61910
void network_session_update_leaving_timeout(c_network_game_session *session)
{
	s_network_session_leaving_data *data = &session->leaving;

	if (network_session_time_since(data->start_time) > g_network_configuration.leave_request_wait_time)
		network_session_close(session);
	else
		network_session_update_leaving(session);
}

static __forceinline bool network_session_state_is_host_local(long state)
{
	bool result = false;
	if (SESSION_STATE_IS_HOSTING(state))
		result = true;
	else
	{
		volatile long unused = state;
	}
	return result;
}

// An established peer with a membership list and at least one other machine can start an election.
// Otherwise losing the host closes the session.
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
	if (SESSION_STATE_IS_LIVE(state) && !network_session_state_is_host_local(state) && session->membership_version != NONE && session->member_count > 1)
	{
		network_observer_close_channel(session->observer, session->member_states[session->host_member_index].channel_index);
		network_session_enter_state_election(session);
	}
	else
	{
		network_session_close(session);
	}
}

// A reservation for a player already present starts out filled and uses no extra slot.
// @retail 0x62eb0
bool network_session_add_reservation(const XUID *identity, c_network_game_session *session, const s_session_id *party_session_id,
	long timeout, long hopper_level)
{
	bool reserved = false;
	s_network_session_reservation *reservations = session->reservations;

	for (s_network_session_reservation *reservation = reservations; reservation < reservations + MAXIMUM_PLAYERS_PER_SESSION; reservation++)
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

// If space runs out, the reservations already made for this group remain active.
// @retail 0x62e70
bool network_session_add_reservations(c_network_game_session *session, const XUID *identities, const s_session_id *party_session_id,
	long count, long timeout, const long *hopper_levels)
{
	bool result = true;

	for (long i = 0; i < count && result; i++)
		result = network_session_add_reservation(&identities[i], session, party_session_id, timeout, hopper_levels[i]);
	return result;
}

static inline long network_session_member_from_remote(c_network_game_session *session, long remote_index)
{
	long channel_index = network_observer_find_channel(session->observer, session->owner_index, remote_index);
	return network_session_find_member_by_channel(session, channel_index);
}

static inline long network_session_member_from_remote_inline(c_network_game_session *session, long remote_index)
{
	long channel_index = network_observer_find_channel(session->observer, session->owner_index, remote_index);
	return network_session_find_member_by_channel_inline(session, channel_index);
}

// The host uses the sender's channel to decide whether the request can start or stop the countdown.
// @retail 0x5dea0
bool network_session_handle_countdown_timer(const s_network_message_countdown_timer *message, c_network_game_session *session, long remote_index)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long member_index = network_session_member_from_remote(session, remote_index);
			if (member_index != NONE && member_index != session->local_member_index)
			{
				network_session_set_countdown(session, message->start, message->countdown, message->mode, member_index,
					message->mode == _countdown_delay_by_player ? message->delaying_player_id : 0);
				result = true;
			}
		}
	}
	return result;
}

// A disband notice cancels a pending join. An established peer treats it as a lost host
// and may elect a replacement.
// @retail 0x5e150
bool network_session_handle_session_disband(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;
	if (network_session_address_is_peer(session, address))
	{
		if (network_session_channel_is_host_address(session, address))
		{
			// The repeated address test here and in the boot handler matches the original's code.
			if (network_session_channel_is_host_address(session, address))
				network_session_close(session);
		}
		else
			network_session_host_lost(session);
		result = true;
	}
	return result;
}

// A boot notice ends a pending join or records that the host expelled this machine.
// @retail 0x5e1a0
bool network_session_handle_session_boot(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;
	if (network_session_address_is_peer(session, address))
	{
		if (network_session_channel_is_host_address(session, address))
		{
			if (network_session_channel_is_host_address(session, address))
				network_session_close(session);
		}
		else
			network_session_disconnect(session, _network_session_disconnect_reason_booted);
		result = true;
	}
	return result;
}

// Losing the host channel cancels a pending join. An established peer may start an election.
// @retail 0x5e5b0
bool network_session_handle_host_decline(c_network_game_session *session, long remote_index)
{
	long channel_index = network_observer_find_channel(session->observer, session->owner_index, remote_index);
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

// The new host counts the peers that are ready to go on. Its own bit is set from the start.
// @retail 0x5e640
bool network_session_handle_peer_ready(c_network_game_session *session, long remote_index)
{
	bool result = false;

	if (session->state == _network_session_state_host_transition)
	{
		long member_index = network_session_member_from_remote(session, remote_index);
		if (member_index != NONE && member_index != session->local_member_index && member_index != session->host_member_index)
		{
			session->transition.ready_mask |= 1 << member_index;
			session->member_states[member_index].needs_reestablishment = result;
			result = true;
		}
	}
	return result;
}

// The host accepts a known peer's channel. A peer replies with a decline and identifies
// the host if it has a live session. A false result leaves the refusal to the dispatcher.
// @retail 0x5e6b0
bool network_session_handle_peer_establish(c_network_game_session *session, long remote_index)
{
	bool result = false;
	long owner = session->owner_index;
	s_network_observer *observer = session->observer;
	long channel_index = network_observer_find_channel(observer, owner, remote_index);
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
		message.has_reason = result;
		message.recognizes_sender = member_index != NONE;
		if (SESSION_STATE_IS_LIVE(session->state))
		{
			message.has_identity = result;
			message.identity = session->members[session->host_member_index].identity;
		}
		network_observer_send_message(observer, owner, channel_index, false, _network_message_type_host_decline, sizeof(message), &message);
	}
done:
	return result;
}

// A refusal applies only while the local slot is empty. This handler returns false
// even when it records the refused identity.
// @retail 0x5f120
bool network_session_handle_player_refuse(c_network_game_session *session, const s_network_message_player_refuse *message, long remote_index)
{
	if (session_state_is_live(session) && network_session_channel_is_host(session, remote_index))
	{
		long slot = message->slot;
		if (slot >= 0 && slot < MAXIMUM_PLAYERS_PER_MACHINE && session->members[session->local_member_index].player_indices[slot] == NONE)
		{
			session->refused_players[slot].is_refused = true;
			memcpy(&session->refused_players[message->slot].user_id, message->identity, sizeof(message->identity));
		}
	}
	return false;
}

// The slot belongs to the sending machine. An empty slot makes the request fail.
// @retail 0x5f190
bool network_session_handle_player_remove(c_network_game_session *session, long remote_index, const s_network_message_player_remove *message)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long member_index = network_session_member_from_remote(session, remote_index);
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

// A peer accepts the host's channel. The host accepts channels for any of its members.
// @retail 0x5f360
bool c_network_game_session::channel_is_host_or_local(long channel_index)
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

// @retail 0x5f3b0
bool c_network_game_session::channel_is_trusted(long channel_index)
{
	return channel_is_host_or_local(channel_index);
}

// The host normally skips machines with no players. A peer stops sending once it begins to leave.
// @retail 0x5f3c0
bool c_network_game_session::channel_may_send(long channel_index, bool force)
{
	c_network_game_session *session = this;
	long member_index = NONE;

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
		if (session->is_session_host() && !force && (!member || !member->player_count))
			return false;
		if (network_session_has_begun_leaving(session) && !session->is_session_host())
			return false;
		result = true;
	}
	return result;
}

// During an election, a peer that acknowledges a host leaves the pending set and enters
// the failed set. Removing its connection from the map restarts the stability timer.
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
			// The first mask is of the members that answer, the second of those that have dropped out.
			dword *masks = &session->election.pending_member_mask;
			if (masks[0] & bit)
				masks[0] &= ~bit;
			if (!(masks[1] & bit))
				masks[1] |= bit;
			if (session_peer_map_set_connected(&session->election.map, &session->members[member_index].identity, false))
				session->election.selection_time = network_session_time_now();
			result = true;
		}
	}
	return result;
}

// The first report marks the member's properties valid even if every value matches the defaults.
// @retail 0x5ed90 standard
bool __stdcall network_session_handle_peer_properties(c_network_game_session *session, long remote_index, const s_network_message_peer_properties *message)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long member_index = network_session_member_from_remote(session, remote_index);
			if (member_index != NONE && member_index != session->local_member_index)
			{
				s_session_member *member = &session->members[member_index];
				bool changed = false;
				if (!member->properties_valid)
				{
					member->properties_valid = true;
					changed = true;
				}
				if (memcmp(&member->properties, message->properties, sizeof(member->properties)) != 0)
				{
					memcpy(&member->properties, message->properties, sizeof(member->properties));
				}
				else if (!changed)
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

// The host accepts a request from the current leader even if it names the same leader again.
// @retail 0x5ee70 standard
bool __stdcall network_session_handle_delegate_leader(c_network_game_session *session, long remote_index, const s_network_message_peer_identity *message)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long member_index = network_session_member_from_remote(session, remote_index);
			long leader_index = network_session_find_member(session, &message->identity);
			if (member_index == session->leader_index && member_index != session->local_member_index && leader_index != NONE)
			{
				if (session->leader_index != leader_index)
				{
					session->leader_index = leader_index;
					session->membership_version++;
					session->membership_change_count++;
				}
				result = true;
			}
		}
	}
	return result;
}

// The reply counts only if both the index and identity match the proposed successor.
// @retail 0x5e340
bool network_session_handle_host_handoff_acknowledge(c_network_game_session *session, long remote_index, const byte *message_data)
{
	bool result = false;

	if (session->state == _network_session_state_host_handoff && session->handoff.is_proposed)
	{
		long member_index = network_session_member_from_remote(session, remote_index);
		if (member_index != NONE && member_index != session->local_member_index && member_index != session->host_member_index)
		{
			short index = ((const s_network_message_handoff *)message_data)->member_index;
			if (index >= 0 && index < session->member_count && index == session->handoff.selected_host_index &&
				memcmp(&((const s_network_message_handoff *)message_data)->identity, session->members[index].words, sizeof(s_session_member_identity)) == 0)
			{
				session->handoff.acknowledged_mask |= 1 << member_index;
				result = true;
			}
		}
	}
	return result;
}

// The leader may ask the host to remove another machine, including the host itself.
// @retail 0x5ef20 standard
bool __stdcall network_session_handle_boot_machine(c_network_game_session *session, long remote_index, const s_network_message_peer_identity *message)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long member_index = network_session_member_from_remote(session, remote_index);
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

// While canceling a join, the peer ignores replies from addresses other than the saved host address.
// @retail 0x5c990
void network_session_handle_join_abort_reply(c_network_game_session *session, const s_network_address_and_port *address)
{
	if (session->state == _network_session_state_leaving_join)
	{
		const s_network_address_and_port *host_address;
		host_address = &session->leaving_join.host_address;
		byte from_host = false;
		unsigned long length;
		length = !(address->address_length <= host_address->address_length) ? host_address->address_length : address->address_length;
		if (address->address_length > 0)
			from_host = address->address_length == host_address->address_length && memcmp(address, host_address, length) == 0;
		if (from_host != 0)
			network_session_close(session);
	}
}

// Normally the host confirms a departure before removing the member. During a handoff
// it updates the candidate or departure mask and leaves the roster in place.
// @retail 0x5c9e0
bool network_session_member_leave(c_network_game_session *session, long member_index)
{
	bool result = false;

	if (!network_session_is_leaving(session))
	{
		s_session_id member_id = session->members[member_index].id;
		s_session_id message = *(s_session_id *)&session->session_id_low;
		network_observer_send_message(session->observer, session->owner_index, session->member_states[member_index].channel_index, true,
			_network_message_type_leave_acknowledge, sizeof(message), &message);
		network_session_remove_member(session, member_index);
		if (session->listener)
			session->listener->member_left(&member_id);
		result = true;
	}
	else
	{
		long state = session->state;
		if (state == _network_session_state_host_handoff)
		{
			network_session_clear_peer(session, member_index);
		}
		else if (state == _network_session_state_host_transition)
		{
			dword &mask = session->transition.leaving_mask;
			if (!(mask & (1 << member_index)))
				mask |= 1 << member_index;
		}
	}
	return result;
}

// This applies the groups of member properties marked by session_parameters_build_update.
// Groups omitted from the update keep their previous values.
// @retail 0x5cac0
void session_parameters_apply_update(s_session_parameters *parameters, const s_session_parameters_update *update)
{
	if (update->name_changed)
	{
		wide_string_copy_bounded(parameters->name, update->name, 16);
		wide_string_copy_bounded(parameters->description, update->description, 32);
	}
	if (update->map_status_changed)
	{
		parameters->map_load_status = update->map_load_status;
		parameters->map_load_percent = update->map_load_percent;
	}
	if (update->network_quality_changed)
	{
		parameters->downstream_bandwidth = update->downstream_bandwidth;
		parameters->estimated_bandwidth = update->estimated_bandwidth;
		parameters->address_translation_mode = update->address_translation_mode;
		memcpy(parameters->member_latency, update->member_latency, sizeof(parameters->member_latency));
	}
	if (update->hopper_map_status_changed)
		memcpy(parameters->hopper_map_status, update->hopper_map_status, sizeof(parameters->hopper_map_status));
	if (update->online_round_status_changed)
		parameters->online_round_status = update->online_round_status;
}

// A peer announces itself when its channel to the host opens. When a channel closes,
// the host forgets the versions sent to that peer so it will receive full updates on return.
// @retail 0x5f480
void c_network_game_session::channel_connection_changed(long channel_index, long remote_index, bool connected)
{
	c_network_game_session *session = this;
	long member_index = network_session_find_member_by_channel_inline(session, channel_index);

	if (member_index == NONE)
		return;
	if (connected)
	{
		if (SESSION_STATE_IS_LIVE(session->state) && member_index == session->host_member_index)
		{
			s_session_id id = *(s_session_id *)&session->session_id_low;
			s_network_session_member_state *state = &session->member_states[member_index];
			if (state->has_channel)
				network_observer_send_message(session->observer, session->owner_index, state->channel_index, false, _network_message_type_peer_establish, sizeof(id), &id);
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
			dword mask = ~(1 << member_index);
			session->transition.notified_mask &= mask;
			session->transition.ready_mask &= mask;
		}
	}
}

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

// Any peer can set or clear the matchmaking stop request. Other changes require the leader's channel.
// A rejected roster or destination leaves other accepted changes in effect.
// @retail 0x5dac0
bool network_session_handle_parameters_request(const s_network_message_parameters_request *message, c_network_game_session *session, long remote_index)
{
	bool result = false;
	if (session_state_is_live(session) && session->is_session_host())
	{
		long channel_index = network_observer_find_channel(session->observer, session->owner_index, remote_index);
		long member_index = network_session_find_member_by_channel(session, channel_index);
		if (member_index != NONE && member_index != session->local_member_index)
		{
			bool changed = false;
			result = true;
			// The leader can change all settings of the party.
			if (member_index == session->leader_index)
			{
				if (message->change_mode && session->session_mode != message->mode)
					network_session_set_mode(session, message->mode);
				// A nonzero language value triggers the change even if change_language is clear.
				if (message->language && session->language != message->language)
				{
					session->language = message->language;
					changed = true;
				}
				if (message->change_privacy && session->privacy != message->privacy)
				{
					session->privacy = message->privacy;
					changed = true;
				}
				if (message->change_lobby_mode && session->lobby_mode != message->lobby_mode)
				{
					session->lobby_mode = message->lobby_mode;
					changed = true;
				}
				if (message->change_end_request && session->is_end_requested != message->game_end_requested)
				{
					session->is_end_requested = message->game_end_requested;
					changed = true;
				}
				if (message->change_hopper && session->matchmaking_list_index != message->matchmaking_list_index)
				{
					session->matchmaking_list_index = message->matchmaking_list_index;
					changed = true;
				}
				if (message->change_lobby_status && session->lobby_status_code != message->lobby_status)
				{
					session->lobby_status_code = message->lobby_status;
					changed = true;
				}
				// The players and machines that take part in the search for a match.
				if (message->change_summary)
				{
					bool valid = message->has_summary;
					if (valid != session->has_roster_summary || memcmp(session->roster_summary, message->summary, sizeof(session->roster_summary)) != 0)
					{
						if (!valid)
						{
							session->has_roster_summary = valid;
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
				// What to play: the map, the kind of simulation, the rules and their name, and the difficulty.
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
				if (message->change_game_variant && memcmp(session->multiplayer_rules, message->multiplayer_rules, sizeof(session->multiplayer_rules)) != 0)
				{
					memcpy(session->multiplayer_rules, message->multiplayer_rules, sizeof(session->multiplayer_rules));
					changed = true;
				}
				if (message->change_name && wcsncmp(session->replicated_name, message->name, NUMBEROF(session->replicated_name)) != 0)
				{
					wchar_t *name = session->replicated_name;
					wcsncpy(name, message->name, NUMBEROF(session->replicated_name) - 1);
					name[NUMBEROF(session->replicated_name) - 1] = 0;
					changed = true;
				}
				if (message->change_editing_status && memcmp(session->leader_is_editing, &message->leader_is_editing, sizeof(message->leader_is_editing)) != 0)
				{
					session->leader_is_editing[0] = message->leader_is_editing;
					changed = true;
				}
				if (message->change_difficulty && session->selected_difficulty != message->difficulty)
				{
					session->selected_difficulty = message->difficulty;
					changed = true;
				}
				// Where the party goes next. It cannot be told to join the session it is in.
				if (message->change_destination)
				{
					bool valid = message->has_destination;
					if (valid != session->has_join_destination || memcmp(&session->join_destination, &message->destination, sizeof(session->join_destination)) != 0)
					{
						if (!valid)
						{
							session->has_join_destination = valid;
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
			// Any other machine can change only this.
			if (message->change_stop_request && session->is_matchmaking_stop_requested != message->matchmaking_stop_requested)
			{
				session->is_matchmaking_stop_requested = message->matchmaking_stop_requested;
				changed = true;
			}
			if (changed)
				session->update_count++;
		}
	}
	return result;
}

// A peer remembers the proposed host and echoes its identity. A departing peer skips
// the reply if the proposal would make it the next host.
// @retail 0x5e210 standard
bool __stdcall network_session_handle_host_handoff(c_network_game_session *session, const s_network_message_handoff *message)
{
	bool result = false;
	if (session_state_is_live(session))
	{
		short member_index = message->member_index;
		if (member_index >= 0 && member_index < session->member_count)
		{
			if (memcmp(&message->identity, session->members[member_index].words, sizeof(message->identity)) == 0 &&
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

// The host accepts an unchanged report without advancing the roster version.
// @retail 0x5f230
bool network_session_handle_player_properties(c_network_game_session *session, long remote_index, const s_network_message_player_properties *message)
{
	bool result = false;
	if (session_state_is_live(session) && session->is_session_host())
	{
		long channel_index = network_observer_find_channel(session->observer, session->owner_index, remote_index);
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

bool network_session_is_full(c_network_game_session *session, long peer_count, long player_count);

// Returns an e_join_refusal. A known member skips the capacity checks.
// @retail 0x62fe0
long network_session_evaluate_join_request(c_network_game_session *session, const s_session_join_request *request)
{
	long result = _join_refusal_none;
	if (!session->is_session_host())
		result = _join_refusal_unavailable;
	else if (session->privacy > _network_session_privacy_private)
		result = _join_refusal_private;
	else
	{
		long state = session->state;
		if (state == _network_session_state_host_handoff || state == _network_session_state_disbanding ||
			state == _network_session_state_host_transition)
			result = _join_refusal_unavailable;
		else if (network_session_find_member(session, &request->member_identity) == NONE)
		{
			long player_count = request->player_count;
			if (network_session_is_full(session, 1, player_count) ||
				!network_session_players_fit(session, player_count, request->player_identities, request->reserves_places))
				result = _join_refusal_full;
		}
	}
	return result;
}

static __forceinline bool session_transition_member_is_notified(s_network_session_transition_data *transition, long index)
{
	dword notified_members = transition->notified_mask;
	dword member_bit = 1 << index;
	return (bool)(notified_members & member_bit);
}

// The new host delays notifying the former host until all other members are ready or leaving.
// A timeout lets it send the notice even if some members have yet to answer.
// @retail 0x62550
void network_session_send_host_reestablish(c_network_game_session *session)
{
	s_network_session_transition_data *transition = &session->transition;
	bool timed_out = false;
	dword done = (1 << transition->former_host_index) | transition->leaving_mask | transition->ready_mask;
	if (done == (1 << session->member_count) - 1)
		timed_out = true;
	else
	{
		long start = transition->start_time;
		if (network_session_time_now() - start >= g_network_configuration.former_host_notification_time)
			timed_out = true;
	}
	for (long i = 0; i < session->member_count; i++)
	{
		if (i == transition->former_host_index && !timed_out)
			continue;
		dword bit = 1 << i;
		if (!session_transition_member_is_notified(transition, i) && session->member_states[i].has_channel)
		{
			long channel_index = session->member_states[i].channel_index;
			s_network_observer *observer = session->observer;
			if (observer->channels[channel_index].state == _network_observer_channel_state_established)
			{
				s_session_id id = *(s_session_id *)&session->session_id_low;
				network_observer_send_message(observer, session->owner_index, channel_index, false, _network_message_type_host_reestablish, sizeof(id), &id);
				transition->notified_mask |= bit;
			}
		}
	}
}

// The new host counts itself as ready and asks peers to confirm the change.
// It can look for a better host once the transition settles.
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
		network_session_enter_state_with_data(session, _network_session_state_host_transition, &transition, sizeof(transition));
		for (long i = 0; i < session->member_count; i++)
		{
			s_network_session_member_state *member = &session->member_states[i];
			if (member->has_channel && session->observer->channels[member->channel_index].state == _network_observer_channel_state_closed)
				network_observer_request_channel(session->observer, member->channel_index);
		}
		network_session_send_host_reestablish(session);
	}
	else
		network_session_enter_state_hosting(session);
}

extern "C" DWORD WINAPI XGetLanguage(void);

// A new session starts with this machine as both host and leader and a clock set to zero.
// The reservation timeout is in milliseconds. NONE holds places indefinitely and zero skips reservations.
// @retail 0x59bd0
bool __stdcall network_session_host(c_network_game_session *session, long network_type, long local, const XNKID *kid, const XNKEY *key,
	long player_count, const XUID *identities, const long *hopper_levels, const s_session_id *party_session_id, long timeout)
{
	bool result = true;
	s_session_member_identity identity;
	if (!network_type)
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
		else if (kid && key)
		{
			if (!network_session_join_key(session, network_type, kid, key, local))
				result = false;
		}
		else if (!network_session_create_key(session, local, network_type))
			result = false;
	}
	if (result)
	{
		session->network_type = network_type;
		memset(&session->update_count, 0, sizeof(s_session_parameters_snapshot));
		session->session_mode = _network_session_mode_lobby;
		session->mode_change_count = 0;
		session->mode_start_time = network_session_time_now();
		session->update_count = 0;
		session->language = get_current_language();
		session->privacy = _network_session_privacy_public;
		session->max_member_count = MAXIMUM_PLAYERS_PER_SESSION;
		session->max_player_count = MAXIMUM_PLAYERS_PER_SESSION;
		session->lobby_mode = _party_purpose_none;
		session->matchmaking_list_index = NONE;
		session->campaign_id = NONE;
		session->map_id = NONE;
		transport_get_random_bytes(8, (byte *)&session->game_id_low);
		session->selected_difficulty = NONE;
		session->delay_start_time = NONE;
		session->voice_relay_index = NONE;
		session->initial_random_state = 0xdeadbeef; // until the host sets a seed for a game
		session->simulation_kind = 1;
		session->is_countdown_active = false;
		session->countdown_time = 0;
		session->countdown_mode = _countdown_delay_none;
		memset(&session->membership_version, 0, sizeof(s_network_session_membership));
		session->has_membership_error = false;
		session->host_member_index = 0;
		session->local_member_index = 0;
		network_session_add_member(session, session->member_count, &identity, false, NONE, party_session_id);
		session->membership_change_count++;
		session->leader_index = 0;
		session->membership_version = 0;
		memset(&session->baseline_membership_version, 0, sizeof(s_network_session_membership));
		session->baseline_membership_version = NONE;
		memset(&session->baseline_parameters_version, 0, sizeof(s_session_parameters_snapshot));
		session->baseline_parameters_version = NONE;
		long clock = -network_session_time_now();
		session->has_clock_offset = true;
		session->clock_offset_ticks = clock;
		session->creation_time = time(NULL);
		network_session_enter_state_hosting(session);
		if (timeout == NONE || timeout > 0)
			network_session_add_reservations(session, identities, party_session_id, player_count, timeout, hopper_levels);
	}
	return result;
}

/* One of s_network_observer::owners, seen from the start of the observer: the records follow 0x14 bytes
   of other fields, and this form counts those into the place of each field. */
struct s_network_observer_owner_view
{
	byte observer_fields[0x14];
	c_network_channel_owner *channel_owner;
	long key_index;
	long uses_local_transport;
};

static __forceinline s_network_observer_owner_view *network_observer_owner_initialize(s_network_observer_owner_view *owner, c_network_game_session *session)
{
	owner->key_index = NONE;
	owner->uses_local_transport = NONE;
	owner->channel_owner = (c_network_channel_owner *)session;
	return owner;
}

// The owner index selects the same slot in the session list and in the channel observer.
// The session stays closed until it hosts a game or starts joining one.
// @retail 0x59ad0
bool network_session_initialize(c_network_game_session *session, long owner_index, s_network_observer *observer,
	c_network_game_session **sessions, long session_kind, long key_index, void *out_of_band_sender)
{
	session->session_kind = session_kind;
	session->key_index = key_index;
	session->out_of_band_sender = out_of_band_sender;
	session->observer = observer;
	*(c_network_game_session ***)session->session_list = sessions;
	session->owner_index = owner_index;
	sessions[owner_index] = session;
	s_network_observer_owner_view *owner = (s_network_observer_owner_view *)((byte *)observer + sizeof(s_network_observer_owner) * session->owner_index);
	network_observer_owner_initialize(owner, session);
	session->network_type = NONE;
	session->host_member_index = NONE;
	session->has_membership_error = false;
	memset(&session->membership_version, 0, sizeof(s_network_session_membership));
	memset(&session->baseline_membership_version, 0, sizeof(s_network_session_membership));
	session->baseline_membership_version = NONE;
	session->membership_version = NONE;
	memset(&session->update_count, 0, sizeof(s_session_parameters_snapshot));
	memset(&session->baseline_parameters_version, 0, sizeof(s_session_parameters_snapshot));
	session->update_count = NONE;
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

// The peer sends the join request out of band once the host channel connects.
// Retries use the same request and nonce.
// @retail 0x62300
void network_session_send_join_request(c_network_game_session *session)
{
	s_network_session_joining_data *data = session_state_joining(session);
	if (network_observer_channel_connect_status(session->observer, data->host_channel_index) == _transport_connect_status_connected)
	{
		if (network_session_time_since(data->request_time) > g_network_configuration.join_request_retry_time)
		{
			s_network_message_join_request message;
			memset(&message, 0, sizeof(message));
			message.version = k_session_query_version;
			message.session_id = *(s_session_id *)&session->session_id_low;
			message.request = data->request;
			network_message_of_band_queue(session->out_of_band_sender, (long)&data->host_address,
				_network_message_type_join_request, sizeof(message), &message);
			data->request_count++;
			data->request_time = network_session_time_now();
		}
	}
}

// The connection and the wait for the first roster and settings have separate time limits.
// Once both updates arrive, the peer is established and signals the leader if it has a channel.
// @retail 0x617c0
void network_session_update_joining(c_network_game_session *session)
{
	s_network_session_joining_data *data = session_state_joining(session);
	if (network_observer_channel_connect_status(session->observer, data->host_channel_index) != _transport_connect_status_connected)
	{
		if (network_session_time_since(data->start_time) > g_network_configuration.join_channel_wait_time)
		{
			session->leave(false);
			return;
		}
	}
	else
	{
		if (data->channel_connected_time == 0)
			data->channel_connected_time = network_session_time_now();
		if (session->membership_version != NONE && session->update_count != NONE)
		{
			network_session_enter_state_established(session);
			s_session_id id = *(s_session_id *)&session->session_id_low;
			s_network_session_member_state *member = &session->member_states[session->leader_index];
			if (member->has_channel)
				network_observer_send_message(session->observer, session->owner_index, member->channel_index,
					false, _network_message_type_peer_establish, sizeof(id), &id);
		}
		else if (network_session_time_since(data->channel_connected_time) > g_network_configuration.join_state_wait_time)
		{
			session->leave(false);
			return;
		}
	}
	if (session->state == _network_session_state_joining)
		network_session_send_join_request(session);
}

// The call that supplies the join nonce stays separate to match the original's code.
#pragma inline_depth(0)
static __forceinline void join_request_generate_nonce(byte *buffer)
{
	transport_get_random_identifier(buffer);
}
#pragma inline_depth(255)

// The first two entries stand for the host and this machine until the host supplies the roster.
// The request nonce also identifies a later cancellation.
// @retail 0x61050
void network_session_enter_state_joining(c_network_game_session *session, long channel_index,
	const s_session_member_identity *host, const s_session_join_request *request, const s_network_address_and_port *address)
{
	s_network_session_joining_data data;
	memset(&data, 0, sizeof(data));
	data.host_channel_index = channel_index;
	data.host_identity = *host;
	data.host_address = *address;
	data.start_time = network_session_time_now();
	data.channel_connected_time = 0;
	data.request = *request;
	join_request_generate_nonce((byte *)data.request.nonce);
	session->user_reset_count++;
	memset(session->refused_players, 0, sizeof(session->refused_players));
	session->host_member_index = 0;
	session->last_sync_reply_time = NONE;
	session->last_sync_request_time = NONE;
	network_session_add_member(session, 0, host, true, channel_index, 0);
	network_session_add_member(session, 1, &request->member_identity, false, NONE, 0);
	session->local_member_index = 1;
	network_session_enter_state_with_data(session, _network_session_state_joining, &data, sizeof(data));
	network_session_send_join_request(session);
}

// Enters a machine in the roster and opens a channel to it. The host refuses a retry if the existing
// member lacks a channel. It reuses the entry only for an exact identity match while waiting for
// properties within the grace period. Otherwise it replaces the entry.
// @retail 0x5c720
bool __stdcall network_session_admit_machine(c_network_game_session *session, const s_session_member_identity *identity,
	long player_count, const XUID *identities, const long *hopper_levels, bool reserve,
	long timeout, const s_session_id *party_session_id, long *reason)
{
	bool result = true;
	s_session_machine machine = identity->machine;
	long member = network_session_find_member_by_machine(session, &machine);
	long channel;
	if (member == NONE)
	{
		long owner = session->owner_index;
		s_network_observer *observer = session->observer;
		channel = network_observer_attach_channel(observer, owner, (const XNADDR *)identity);
		if (channel == NONE)
		{
			result = false;
			*reason = _join_refusal_no_channel;
			goto done;
		}
	}
	else
	{
		s_network_session_member_state *state = &session->member_states[member];
		if (!state->has_channel)
		{
			result = false;
			*reason = _join_refusal_member_without_channel;
			goto done;
		}
		if (!memcmp(session->members[member].words, identity, sizeof(*identity)))
		{
			long time = state->join_time;
			long now = network_session_time_now();
			if (!session->members[member].properties_valid && now - time < g_network_configuration.member_properties_grace_time)
				goto done;
		}
		network_session_remove_member(session, member);
		channel = network_observer_attach_channel(session->observer, session->owner_index, (const XNADDR *)identity);
		if (channel != NONE)
			network_observer_close_channel(session->observer, channel);
		else
		{
			result = false;
			*reason = _join_refusal_no_channel;
			goto done;
		}
	}
	if (reserve)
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
			network_session_add_reservation(&identities[i], session, party_session_id, timeout, hopper_levels[i]);
		}
	}
	network_session_add_member(session, session->member_count, identity, true, channel, party_session_id);
	network_observer_request_channel(session->observer, channel);
	session->membership_version++;
	session->membership_change_count++;
done:
	return result;
}

// A nonzero reason refuses the join immediately. If admission fails later, the host
// sends the reason it received from network_session_admit_machine.
// @retail 0x630f0
bool network_session_reply_join_request(c_network_game_session *session, long address,
	const s_session_join_request *request, long reason)
{
	bool result = false;
	if (!reason && network_session_admit_machine(session, &request->member_identity, request->player_count,
		request->player_identities, request->hopper_levels,
		request->reserves_places, request->reservation_timeout,
		(const s_session_id *)request->party_session_id, &reason))
		result = true;
	else
	{
		s_network_message_join_refuse message;
		memset(&message, 0, sizeof(message));
		message.session_id.low = session->session_id_low;
		message.session_id.high = session->session_id_high;
		message.reason = reason;
		network_message_of_band_queue(session->out_of_band_sender, address, _network_message_type_join_refuse, sizeof(message), &message);
	}
	return result;
}

#pragma inline_depth(0)
// A peer confirms the new host and resumes normal updates. The former host announces the
// successor to the other members before following through on a pending departure.
// @retail 0x5e3f0
bool __stdcall network_session_handle_host_reestablish(c_network_game_session *session, const s_network_address_and_port *address)
{
	long member = network_session_find_member_by_address(session, address);
	bool was_host = false;
	bool leave = false;
	if (member != NONE && member != session->local_member_index)
	{
		long state = session->state;
		bool take = false;
		if (state == _network_session_state_election)
			take = true;
		else if (SESSION_STATE_IS_LIVE(state))
		{
			long host = session->host_member_index;
			if (member != host)
			{
				if (member == session->pending_host_index)
					take = true;
				else if (!session->is_session_host())
				{
					s_network_session_member_state *host_state = &session->member_states[host];
					__assume(host_state != NULL);
					long owner = session->owner_index;
					if (!network_observer_channel_is_responsive(session->observer, owner, host_state->channel_index))
						take = true;
				}
			}
		}
		if (take)
		{
			if (session->is_session_host())
			{
				s_network_message_host_decline message;
				memset(&message, 0, sizeof(message));
				message.session_id = *(s_session_id *)&session->session_id_low;
				message.has_reason = true;
				message.recognizes_sender = true;
				message.has_identity = true;
				memcpy(&message.identity, &session->members[member].identity, sizeof(message.identity));
				network_session_send_to_members(session, _send_on_channel, _network_message_type_host_decline, sizeof(message), &message);
				was_host = true;
				if (session->state == _network_session_state_host_handoff && *(byte *)&session->handoff.is_leaving)
					leave = true;
			}
			session->host_member_index = member;
			session->pending_host_index = NONE;
			if (was_host)
				network_session_reset_membership(session, false);
			if (session->state != _network_session_state_leaving)
				network_session_enter_state_established(session);
		}
	}
	if (network_session_address_is_peer(session, address))
	{
		s_session_id id = *(s_session_id *)&session->session_id_low;
		s_network_session_member_state *member_state = &session->member_states[session->host_member_index];
		if (member_state->has_channel)
			network_observer_send_message(session->observer, session->owner_index, member_state->channel_index,
				false, _network_message_type_peer_reestablish, sizeof(id), &id);
		if (leave)
			session->leave(false);
		return true;
	}
	return false;
}
#pragma inline_depth()

bool transport_security_find_address(long key_index, long local, word port, const XNADDR *xnaddr, s_network_address_and_port *address);

__forceinline long network_session_time_now(void);

// A join closes any previous copy of the same session and opens a channel to the remote host.
// Success means the join has started. The peer still needs the host's first updates.
// @retail 0x59e50
bool __stdcall network_session_join(c_network_game_session *session, long network_type, long local,
	const XNKID *kid, const XNKEY *key, const s_session_member_identity *host,
	long player_count, const XUID *identities, const long *hopper_levels, const long *hopper_ratings,
	bool reserves_places, long timeout, const s_session_id *party_session_id, const void *details)
{
	bool result = false;
	c_network_game_session *existing = network_session_manager_find_session(
		*(s_network_session_list **)session->session_list, (const s_session_id *)kid);
	if (existing)
		network_session_close(existing);
	if (g_transport_globals.initialized && g_transport_globals.started)
		transport_title_address_update();
	XNADDR identity = (*(XNADDR *)g_transport_and_bandwidth_globals.title_xnet_address);
	if (g_transport_and_bandwidth_globals.has_own_address)
	{
		network_session_release_key(session);
		if (transport_security_register_key(session->key_index, local, false, kid, key))
		{
			network_session_set_key(session, local, kid, key);
			s_network_address_and_port address;
			if (transport_security_find_address(session->key_index, local, k_message_gateway_port, (const XNADDR *)host, &address))
			{
				bool loopback = false;
				if (address.address_length == k_ipv4_address_length)
					loopback = address.ipv4_address == k_ipv4_loopback_address;
				if (!loopback)
				{
					long owner = session->owner_index;
					s_network_observer *observer = session->observer;
					long channel = network_observer_attach_channel(observer, owner, (const XNADDR *)host);
					if (channel == NONE)
						result = false;
					else
					{
						session->network_type = network_type;
						memset(&session->update_count, 0, sizeof(s_session_parameters_snapshot));
						session->update_count = NONE;
						session->has_membership_error = false;
						memset(&session->membership_version, 0, sizeof(s_network_session_membership));
						session->membership_version = NONE;
						session->host_member_index = NONE;
						memset(session->member_states, 0, sizeof(session->member_states));
						session->local_member_index = NONE;
						session->clock_offset_ticks = -network_session_time_now();
						session->has_clock_offset = true;
						s_session_join_request request;
						memset(&request, 0, sizeof(request));
						request.player_count = player_count;
						memcpy(request.player_identities, identities, player_count * sizeof(*identities));
						memcpy(request.hopper_levels, hopper_levels, player_count * sizeof(long));
						memcpy(request.hopper_ratings, hopper_ratings, player_count * sizeof(long));
						request.reserves_places = reserves_places;
						if (reserves_places)
							request.reservation_timeout = timeout;
						memcpy(request.party_session_id, party_session_id, sizeof(*party_session_id));
						memcpy(&request.member_identity, &identity, sizeof(identity));
						if (details)
							memcpy(&request.details, details, sizeof(request.details));
						network_session_enter_state_joining(session, channel, host, &request, &address);
						result = true;
					}
				}
			}
		}
	}
	if (!result)
		network_session_release_key(session);
	return result;
}

// The listener can queue a request that passes the host's checks. Without a listener,
// the host replies immediately. A failed check always gets an immediate refusal.
// @retail 0x63080
bool __stdcall network_session_handle_join_request(c_network_game_session *session, const s_network_message_session_query *message,
	const s_network_address_and_port *address)
{
	s_session_join_request request;
	memcpy(&request, &((const s_network_message_join_request *)message)->request, sizeof(request));
	long reason = network_session_evaluate_join_request(session, &request);
	if (!reason && session->listener)
		session->listener->join_requested(address, &request);
	else
		network_session_reply_join_request(session, (long)address, &request, reason);
	return true;
}

inline long count_bits(dword value);

// The host considers only peers to which it has sent the latest roster and settings. If it plans
// to stay, a successor must also reach every member and rank higher than the current host.
// If the search expires, the host stays in charge or disbands if it needs to leave.
// @retail 0x61ac0
void __stdcall network_session_update_host_handoff(c_network_game_session *session)
{
	s_network_session_handoff_data *choice = &session->handoff;
	bool complete = false;
	// Pick the best candidate that has everything it needs to take over.
	if (choice->selected_host_index == NONE)
	{
		if (choice->candidate_mask)
		{
			long selected = choice->is_leaving ? NONE : session->local_member_index;
			dword eligible = 0;
			for (long i = 0; i < session->member_count; i++)
			{
				if ((choice->candidate_mask & (1 << i)) &&
					session->member_states[i].last_membership_version == session->membership_version &&
					session->member_states[i].last_parameters_version == session->update_count &&
					(choice->is_leaving || ((dword *)session->members[i].properties.member_latency)[_reachable_member_mask] == (1u << session->member_count) - 1))
				{
					eligible |= 1 << i;
					if (selected == NONE || network_session_member_is_better_host(session->members, i, selected, session->member_count))
						selected = i;
				}
			}
			if (selected == session->local_member_index)
			{
				if (eligible == choice->candidate_mask)
					complete = true;
			}
			else if (selected != NONE)
			{
				choice->selected_host_index = selected;
				choice->candidate_mask &= ~(1 << selected);
			}
		}
		else
			complete = true;
	}
	if (choice->selected_host_index != NONE)
	{
		// Tell everyone who it is, and wait until they have confirmed it.
		if (!choice->is_proposed)
		{
			s_network_message_handoff message;
			memset(&message, 0, sizeof(message));
			message.session_id = *(s_session_id *)&session->session_id_low;
			message.member_index = (short)choice->selected_host_index;
			message.identity = session->members[choice->selected_host_index].identity;
			network_session_send_to_members(session, _send_on_channel, _network_message_type_host_handoff, sizeof(message), &message);
			choice->is_proposed = true;
			choice->proposal_time = network_session_time_now();
			choice->acknowledged_mask = 1 << session->local_member_index;
		}
		if (choice->is_proposed && !choice->is_committed)
		{
			long proposal_start = choice->proposal_time;
			long elapsed = network_session_time_now() - proposal_start;
			bool commit = false;
			if (choice->acknowledged_mask == (1u << session->member_count) - 1)
				commit = true;
			// After the wait, the successor's own acknowledgement is enough.
			else if (elapsed >= g_network_configuration.host_proposal_wait_time)
			{
				if (choice->acknowledged_mask & (1 << choice->selected_host_index))
					commit = true;
				else
					network_session_clear_peer(session, choice->selected_host_index);
			}
			// Tell the successor to take over.
			if (commit)
			{
				s_session_id id = *(s_session_id *)&session->session_id_low;
				s_network_session_member_state *member = &session->member_states[choice->selected_host_index];
				if (member->has_channel)
					network_observer_send_message(session->observer, session->owner_index, member->channel_index, false,
						_network_message_type_host_transition, sizeof(id), &id);
				choice->is_committed = true;
				choice->commit_time = network_session_time_now();
				session->pending_host_index = choice->selected_host_index;
			}
		}
		// A successor that does not take over in time is given up, and the search starts again.
		if (choice->is_committed)
		{
			long commit_time = choice->commit_time;
			if (network_session_time_now() - commit_time >= g_network_configuration.host_commit_wait_time)
				network_session_clear_peer(session, choice->selected_host_index);
		}
	}
	else
	{
		long search_start = choice->search_start_time;
		if (network_session_time_now() - search_start >= g_network_configuration.successor_search_time)
			complete = true;
	}
	if (complete)
	{
		bool leave = choice->is_leaving;
		network_session_enter_state_hosting(session);
		if (leave)
			session->leave(true);
	}
}

enum { k_election_early_resend_time = 500 };  /* milliseconds */

// Each peer circulates its choice of host. This machine can take over when every remaining
// peer agrees. If any peers drop out, the choice must also stay stable for a time.
// @retail 0x61ef0
void __stdcall network_session_update_election(c_network_game_session *session)
{
	long one = 1;
	// The original keeps one true for two uses: look for a better host later, and send out of band.
	bool yes = true;
	s_network_session_election_data *election = &session->election;
	// Give up the members that have not answered in time.
	for (long i = 0; i < session->member_count; i++)
	{
		if (i != session->local_member_index)
		{
			// The original reads the mask from memory again for each member.
			dword pending = *(volatile dword *)&election->pending_member_mask;
			dword bit = one << i;
			if (pending & bit)
			{
				if (network_session_time_since(election->answer_times[i]) >= g_network_configuration.election_peer_wait_time)
				{
					election->pending_member_mask &= ~bit;
					election->failed_member_mask |= bit;
				}
				if (election->pending_member_mask & bit)
					continue;
			}
			if (!(election->failed_member_mask & bit) && network_session_time_since(election->start_time) >= g_network_configuration.election_peer_wait_time)
				election->failed_member_mask |= bit;
		}
	}
	// If this machine is the choice, take over once everyone else agrees or has failed.
	if (election->selected_host_index == session->local_member_index)
	{
		long failed = 0;
		long missing = 0;
		s_session_peer_map *map = &election->map;
		for (long i = 0; i < session->member_count; i++)
		{
			if (election->failed_member_mask & (one << i))
				failed++;
			else
			{
				long index = session_peer_map_find_machine(map, &session->members[i].identity);
				bool present = false;
				if (index != NONE)
					present = (map->connected_mask & (one << index)) != 0;
				if (!present)
					missing++;
			}
		}
		if ((failed <= 0 || (network_session_time_since(election->start_time) >= g_network_configuration.election_peer_wait_time &&
			network_session_time_since(election->selection_time) >= g_network_configuration.election_stability_time)) && !missing)
			network_session_become_host(session, yes);
	}
	// If the choice itself has failed, start again with this machine's own proposal.
	else if (election->failed_member_mask & (one << election->selected_host_index))
	{
		election->selected_host_index = network_session_build_peer_map(session, &election->map);
		election->selection_time = network_session_time_now();
	}
	if (session->state == _network_session_state_election)
	{
		// Send the choice to everyone at intervals, and sooner after a change of candidate or connections.
		if (!election->send_time || network_session_time_since(election->send_time) >= g_network_configuration.election_resend_time ||
			(election->selection_time - election->send_time > 0 && network_session_time_since(election->send_time) >= k_election_early_resend_time))
		{
			s_network_message_election message;
			memset(&message, 0, sizeof(message));
			message.session_id = *(s_session_id *)&session->session_id_low;
			memcpy(&message.map, &election->map, sizeof(message.map));
			for (long i = 0; i < session->member_count; i++)
			{
				s_network_session_member_state *member = &session->member_states[i];
				if (member->has_channel)
					network_observer_send_message(session->observer, session->owner_index, member->channel_index, yes,
						_network_message_type_election, sizeof(message), &message);
			}
			election->send_time = network_session_time_now();
		}
		if (network_session_time_since(election->start_time) >= g_network_configuration.host_election_time)
			network_session_close(session);
	}
}

// The peer applies changes to a copy of its settings. A mismatched base version, invalid roster
// summary or destination pointing back to this session makes the update fail.
// @retail 0x5d5a0
bool __stdcall network_session_merge_parameters_update(c_network_game_session *session, const byte *update_data, byte *output_data)
{
	s_session_parameters_snapshot *output = (s_session_parameters_snapshot *)output_data;
	const s_message_parameters_update *update = (const s_message_parameters_update *)update_data;
	bool result = false;
	memcpy(output, &session->update_count, sizeof(*output));
	if (update->baseline_update_count != NONE && update->baseline_update_count != session->update_count)
		goto done;
	output->update_count = update->update_count;
	bool valid = true;
	// The receiving machine times a new mode from the moment it applies the change.
	if (update->has_mode_update_byte)
	{
		output->mode = update->session_mode;
		output->mode_change_count = update->mode_change_count;
		output->mode_start_time = network_session_time_now();
	}
	if (update->has_language_byte)
		memcpy(&output->language, &update->language, sizeof(output->language));
	if (update->has_privacy_byte)
		memcpy(&output->privacy, &update->privacy, sizeof(output->privacy));
	if (update->has_capacity_limits_byte)
		memcpy(&output->max_member_count, &update->maximum_member_count, sizeof(output->max_member_count) + sizeof(output->max_player_count));
	if (update->has_listing_update_byte)
	{
		output->has_listing_id = update->has_listing_id_byte;
		if (update->has_listing_id_byte)
			memcpy(output->listing_id, update->listing_id, sizeof(output->listing_id));
	}
	if (update->has_lobby_mode_byte)
		memcpy(&output->lobby_mode, &update->lobby_mode, sizeof(output->lobby_mode));
	if (update->has_end_request_update_byte)
		memcpy(&output->is_end_requested, &update->game_end_requested_byte, sizeof(output->is_end_requested));
	if (update->has_hopper_update_byte)
		memcpy(&output->matchmaking_list_index, &update->hopper_index, sizeof(output->matchmaking_list_index));
	if (update->has_stop_request_update_byte)
		memcpy(&output->is_matchmaking_stop_requested, &update->matchmaking_stop_requested_byte, sizeof(output->is_matchmaking_stop_requested));
	if (update->has_matchmaking_result_byte)
		memcpy(&output->lobby_status_code, &update->lobby_status, sizeof(output->lobby_status_code));
	if (update->has_matchmaking_progress_byte)
	{
		switch (update->progress.kind)
		{
		case _matchmaking_progress_searching:
			session_property_value_set_searching(&output->progress, update->progress.search_step,
				update->progress.maximum_search_step, update->progress.valid_result_count, update->progress.public_player_count);
			break;
		case _matchmaking_progress_gathering:
			session_property_value_set_gathering(&output->progress, update->progress.remaining_gather_time);
			break;
		case _matchmaking_progress_waiting_to_start:
			session_property_value_set_waiting_to_start(&output->progress, update->progress.remaining_start_time);
			break;
		case _matchmaking_progress_waiting_for_members:
			session_property_value_set_waiting_for_members(&output->progress);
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
	if (update->has_summary_update_byte)
	{
		if (!update->has_summary_byte)
		{
			output->has_roster_summary = false;
			memset(output->roster_summary, 0, sizeof(output->roster_summary));
		}
		else if (session_summary_valid((const s_session_summary *)(update->session_summary)))
		{
			output->has_roster_summary = true;
			memcpy(output->roster_summary, update->session_summary, sizeof(output->roster_summary));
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
	if (update->has_map_update_byte)
	{
		output->campaign_id = update->campaign_id;
		output->map_id = update->map_id;
		char *name = output->scenario_path;
		strncpy(name, update->scenario_text, sizeof(output->scenario_path));
		name[sizeof(output->scenario_path) - 1] = 0;
	}
	if (update->has_game_id_byte)
		memcpy(&output->game_id_low, update->game_id, sizeof(update->game_id));
	if (update->has_random_seed_byte)
		memcpy(&output->initial_random_state, &update->initial_random_seed, sizeof(output->initial_random_state));
	if (update->has_simulation_kind_byte)
		memcpy(&output->simulation_kind, &update->simulation_kind, sizeof(output->simulation_kind));
	if (update->has_game_variant_byte)
		memcpy(output->multiplayer_rules, update->game_variant, sizeof(output->multiplayer_rules));
	if (update->has_name_byte)
	{
		wchar_t *name = output->replicated_name;
		wcsncpy(name, update->name_text, NUMBEROF(output->replicated_name) - 1);
		name[NUMBEROF(output->replicated_name) - 1] = 0;
	}
	if (update->has_roster_update_byte)
	{
		output->has_game_roster = update->has_game_roster_byte;
		memcpy(output->game_machines, update->game_machines, sizeof(output->game_machines));
		memcpy(output->game_players, update->entries, sizeof(output->game_players));
	}
	if (update->has_editing_status_byte)
		output->leader_is_editing = update->leader_is_editing_byte;
	if (update->has_difficulty_update_byte)
		output->selected_difficulty = update->difficulty_bits;
	// Both kinds of delay carry a start time. Only one of them names the player who caused it.
	if (update->has_countdown_update_byte)
	{
		output->is_countdown_active = update->countdown_active_byte;
		output->countdown_time = update->countdown_seconds;
		long mode = update->countdown_mode;
		output->countdown_mode = mode;
		if (mode == _countdown_delay_by_player)
		{
			output->delay_start_time = update->countdown_delay_time;
			memcpy(output->delaying_player_id, update->delaying_player_id, sizeof(output->delaying_player_id));
		}
		else
		{
			if (mode == _countdown_delay_by_machines)
				output->delay_start_time = update->countdown_delay_time;
			else
				output->delay_start_time = NONE;
			memset(output->delaying_player_id, 0, sizeof(output->delaying_player_id));
		}
	}
	if (update->has_destination_update_byte)
	{
		if (!update->has_destination_byte)
		{
			output->has_join_destination = false;
			memset(output->join_destination, 0, sizeof(output->join_destination));
		}
		else
		{
			const byte *destination = update_data + offsetof(s_message_parameters_update, destination);
			if (network_session_id_differs(session, (const s_session_join_destination *)destination))
			{
				output->has_join_destination = true;
				memcpy(output->join_destination, destination, sizeof(output->join_destination));
			}
			else
				valid = false;
		}
	}
	if (update->has_voice_relay_update_byte)
		output->voice_relay_index = update->voice_relay_member_index;
	result = valid;
done:
	return result;
}

// The host sends only groups that differ from the previous settings. With no previous copy,
// the base version is NONE and the update includes every group.
// @retail 0x609e0
void __stdcall network_session_build_parameters_update(c_network_game_session *session, const byte *current_data, const byte *previous_data, byte *update_data)
{
	s_message_parameters_update *update = (s_message_parameters_update *)update_data;
	const s_session_parameters_snapshot *previous = (const s_session_parameters_snapshot *)previous_data;
	const s_session_parameters_snapshot *current = (const s_session_parameters_snapshot *)current_data;
	memset(update, 0, sizeof(*update));
	memcpy(&update->header, &session->session_id_low, sizeof(update->header));
	update->update_count = current->update_count;
	long base_version;
	if (!previous)
		base_version = NONE;
	else
		base_version = previous->update_count;
	update->baseline_update_count = base_version;
	if (!previous || (current->mode_change_count != previous->mode_change_count || current->mode != previous->mode))
	{
		update->has_mode_update_byte = true;
		memcpy(&update->session_mode, &current->mode, sizeof(update->session_mode));
		memcpy(&update->mode_change_count, &current->mode_change_count, sizeof(update->mode_change_count));
		update->requires_mode_acknowledgement_byte = session->awaiting_mode_acks_byte;
	}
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
	if (!previous || (current->max_member_count != previous->max_member_count || current->max_player_count != previous->max_player_count))
	{
		update->has_capacity_limits_byte = true;
		memcpy(&update->maximum_member_count, &current->max_member_count, sizeof(update->maximum_member_count) + sizeof(update->player_capacity));
	}
	if (!previous || current->has_listing_id != previous->has_listing_id || memcmp(current->listing_id, previous->listing_id, sizeof(current->listing_id)))
	{
		update->has_listing_update_byte = true;
		byte listing_present = current->has_listing_id;
		update->has_listing_id_byte = listing_present;
		if (listing_present)
			memcpy(update->listing_id, current->listing_id, sizeof(update->listing_id));
	}
	if (!previous || memcmp(&current->lobby_mode, &previous->lobby_mode, sizeof(current->lobby_mode)))
	{
		update->has_lobby_mode_byte = true;
		memcpy(&update->lobby_mode, &current->lobby_mode, sizeof(update->lobby_mode));
	}
	if (!previous || memcmp(&current->is_end_requested, &previous->is_end_requested, sizeof(current->is_end_requested)))
	{
		update->has_end_request_update_byte = true;
		memcpy(&update->game_end_requested_byte, &current->is_end_requested, sizeof(update->game_end_requested_byte));
	}
	if (!previous || memcmp(&current->matchmaking_list_index, &previous->matchmaking_list_index, sizeof(current->matchmaking_list_index)))
	{
		update->has_hopper_update_byte = true;
		memcpy(&update->hopper_index, &current->matchmaking_list_index, sizeof(update->hopper_index));
	}
	if (!previous || memcmp(&current->is_matchmaking_stop_requested, &previous->is_matchmaking_stop_requested, sizeof(current->is_matchmaking_stop_requested)))
	{
		update->has_stop_request_update_byte = true;
		memcpy(&update->matchmaking_stop_requested_byte, &current->is_matchmaking_stop_requested, sizeof(update->matchmaking_stop_requested_byte));
	}
	if (!previous || memcmp(&current->lobby_status_code, &previous->lobby_status_code, sizeof(current->lobby_status_code)))
	{
		update->has_matchmaking_result_byte = true;
		memcpy(&update->lobby_status, &current->lobby_status_code, sizeof(update->lobby_status));
	}
	// The progress kind selects search details, gathering time or the delay before the match starts.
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
			memcpy(&update->progress.remaining_gather_time, &current->progress.remaining_gather_time, sizeof(update->progress.remaining_gather_time));
		else if (update->progress.kind == _matchmaking_progress_waiting_to_start)
			memcpy(&update->progress.remaining_start_time, &current->progress.remaining_start_time, sizeof(update->progress.remaining_start_time));
	}
	if (!previous || current->has_roster_summary != previous->has_roster_summary ||
		memcmp(current->roster_summary, previous->roster_summary, sizeof(current->roster_summary)))
	{
		update->has_summary_update_byte = true;
		update->has_summary_byte = current->has_roster_summary;
		memcpy(update->session_summary, current->roster_summary, sizeof(update->session_summary));
	}
	if (!previous || current->has_round_id != previous->has_round_id || memcmp(current->round_id, previous->round_id, sizeof(current->round_id)))
	{
		update->has_round_update_byte = true;
		update->has_round_id_byte = current->has_round_id;
		memcpy(update->round_id, current->round_id, sizeof(update->round_id));
	}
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
	if (!previous || memcmp(&current->initial_random_state, &previous->initial_random_state, sizeof(current->initial_random_state)))
	{
		update->has_random_seed_byte = true;
		memcpy(&update->initial_random_seed, &current->initial_random_state, sizeof(update->initial_random_seed));
	}
	if (!previous || memcmp(&current->simulation_kind, &previous->simulation_kind, sizeof(current->simulation_kind)))
	{
		update->has_simulation_kind_byte = true;
		memcpy(&update->simulation_kind, &current->simulation_kind, sizeof(update->simulation_kind));
	}
	if (!previous || memcmp(current->multiplayer_rules, previous->multiplayer_rules, sizeof(current->multiplayer_rules)))
	{
		update->has_game_variant_byte = true;
		memcpy(update->game_variant, current->multiplayer_rules, sizeof(update->game_variant));
	}
	if (!previous || wcsncmp(current->replicated_name, previous->replicated_name, NUMBEROF(current->replicated_name)))
	{
		update->has_name_byte = true;
		wchar_t *updated_name = update->name_text;
		wcsncpy(updated_name, current->replicated_name, NUMBEROF(update->name_text) - 1);
		updated_name[NUMBEROF(update->name_text) - 1] = 0;
	}
	if (!previous || current->has_game_roster != previous->has_game_roster ||
		memcmp(current->game_machines, previous->game_machines, sizeof(current->game_machines)) ||
		memcmp(current->game_players, previous->game_players, sizeof(current->game_players)))
	{
		update->has_roster_update_byte = true;
		update->has_game_roster_byte = current->has_game_roster;
		memcpy(update->game_machines, current->game_machines, sizeof(update->game_machines));
		memcpy(update->entries, current->game_players, sizeof(update->entries));
	}
	// The same record under a second name: the original reads it into another register from here on.
	const s_session_parameters_snapshot *baseline = previous;
	if (!baseline || memcmp(&current->leader_is_editing, &baseline->leader_is_editing, sizeof(current->leader_is_editing)))
	{
		update->has_editing_status_byte = true;
		memcpy(&update->leader_is_editing_byte, &current->leader_is_editing, sizeof(update->leader_is_editing_byte));
	}
	if (!baseline || memcmp(&current->selected_difficulty, &baseline->selected_difficulty, sizeof(current->selected_difficulty)))
	{
		update->has_difficulty_update_byte = true;
		memcpy(&update->difficulty_bits, &current->selected_difficulty, sizeof(update->difficulty_bits));
	}
	if (!baseline || current->is_countdown_active != baseline->is_countdown_active ||
		(current->countdown_time != baseline->countdown_time || current->countdown_mode != baseline->countdown_mode ||
		current->delay_start_time != baseline->delay_start_time ||
		memcmp(current->delaying_player_id, baseline->delaying_player_id, sizeof(current->delaying_player_id))))
	{
		update->has_countdown_update_byte = true;
		update->countdown_active_byte = current->is_countdown_active;
		update->countdown_seconds = current->countdown_time;
		update->countdown_mode = current->countdown_mode;
		update->countdown_delay_time = current->delay_start_time;
		memcpy(update->delaying_player_id, current->delaying_player_id, sizeof(update->delaying_player_id));
	}
	if (!baseline || current->has_join_destination != baseline->has_join_destination ||
		memcmp(current->join_destination, baseline->join_destination, sizeof(current->join_destination)))
	{
		update->has_destination_update_byte = true;
		update->has_destination_byte = current->has_join_destination;
		memcpy(update->destination_bytes, current->join_destination, sizeof(update->destination_bytes));
	}
	if (!baseline || memcmp(&current->voice_relay_index, &baseline->voice_relay_index, sizeof(current->voice_relay_index)))
	{
		update->has_voice_relay_update_byte = true;
		memcpy(&update->voice_relay_member_index, &current->voice_relay_index, sizeof(update->voice_relay_member_index));
	}
}

/* The call order and the separate result flags match the original's code. */
#pragma inline_depth(0)
// An election compares the proposed hosts or prompts the current host to reestablish contact.
// A true result suppresses the dispatcher's refusal. A false result supplies the reason and
// can also identify the host that this machine recognizes.
// @retail 0x5e7f0
bool __stdcall network_session_handle_election(c_network_game_session *session, const s_network_address_and_port *address, const void *message,
	long *reason, bool *has_identity, s_session_member_identity *identity)
{
	long sender = network_session_find_member_by_address(session, address);
	long state = session->state;
	bool result = false;
	bool proceed = false;
	bool acknowledge = false;
	bool silent = false;
	if (!state || state == _network_session_state_disconnected)
	{
		*reason = _election_refusal_no_session;
	}
	else if (state == _network_session_state_election)
	{
		proceed = true;
	}
	else
	{
		bool invalid = state <= _network_session_state_leaving_join || state > _network_session_state_host_transition;
		if (invalid)
		{
			*reason = _election_refusal_joining;
		}
		else if (network_session_has_begun_leaving(session) && !session->is_session_host())
		{
			*reason = _election_refusal_leaving;
		}
		else if (state == _network_session_state_host_transition)
		{
			silent = true;
			if (sender != NONE)
				acknowledge = true;
		}
		else
		{
			long host = session->host_member_index;
			const s_session_member_identity *host_identity = &session->members[host].identity;
			s_network_session_member_state *host_state = &session->member_states[host];
			bool identity_equal = memcmp(host_identity, &((const s_network_message_election *)message)->map, sizeof(*host_identity)) == 0;
			if (session->is_session_host())
			{
				if (sender == NONE)
				{
					*reason = _election_refusal_unknown_to_host;
					*has_identity = true;
					*identity = *host_identity;
				}
				else
				{
					silent = true;
					acknowledge = true;
				}
			}
			else
			{
				long owner = session->owner_index;
				if (network_observer_channel_is_responsive(session->observer, owner, host_state->channel_index))
				{
					if (identity_equal)
					{
						*reason = _election_refusal_host_responds;
						*has_identity = true;
						*identity = *host_identity;
					}
					else
					{
						*reason = _election_refusal_other_host;
						*has_identity = true;
						*identity = *host_identity;
					}
				}
				else if (session->membership_version == NONE)
				{
					*reason = _election_refusal_no_roster;
				}
				else if (session->observer->channels[host_state->channel_index].state == _network_observer_channel_state_established && !identity_equal)
				{
					silent = true;
				}
				else
				{
					proceed = true;
				}
			}
		}
	}
	if (proceed)
	{
		if (session->state != _network_session_state_election)
			network_session_enter_state_election(session);
		if (sender == NONE || sender == session->local_member_index)
		{
			*reason = _election_refusal_unknown_sender;
		}
		else
		{
			byte received[sizeof(s_session_peer_map)];
			s_session_member_identity *remote = &session->members[sender].identity;
			s_session_member_identity *local = &session->members[session->local_member_index].identity;
			memcpy(received, &((const s_network_message_election *)message)->map, sizeof(received));
			bool better = false;
			bool same = false;
			session_peer_map_update_reachable(local, (s_session_peer_map *)received, remote);
			s_network_session_election_data *election = &session->election;
			s_session_peer_map *map = &election->map;
			session_peer_map_update_reachable(local, map, remote);
			long selected = network_session_find_member(session, &((const s_session_peer_map *)received)->proposed_host);
			long version = ((s_session_peer_map *)received)->membership_version;
			long old_version = election->map.membership_version;
			bool refused = false;
			// A known candidate with a newer roster takes priority. For the same version,
			// more reachable machines win, then higher bandwidth, then a lower member index.
			if (version > old_version)
			{
				if (selected != NONE)
					better = true;
			}
			else if (version == old_version)
			{
				if (selected == NONE || selected != ((s_session_peer_map *)received)->host_member_index)
				{
					dword bit = 1 << sender;
					election->pending_member_mask &= ~bit;
					election->failed_member_mask |= bit;
					*reason = _election_refusal_other_candidate;
					refused = true;
				}
				else if (selected == election->map.host_member_index)
					same = true;
				else
				{
					long old_count = count_bits(map->reachable_mask);
					long new_count = count_bits(((s_session_peer_map *)received)->reachable_mask);
					if (new_count > old_count)
						better = true;
					else if (new_count == old_count)
					{
						if (((s_session_peer_map *)received)->host_bandwidth_estimate > election->map.host_bandwidth_estimate)
							better = true;
						else if (((s_session_peer_map *)received)->host_bandwidth_estimate == election->map.host_bandwidth_estimate &&
							((s_session_peer_map *)received)->host_member_index < election->map.host_member_index)
							better = true;
					}
				}
			}
			if (!refused)
			{
				dword bit = 1 << sender;
				election->pending_member_mask |= bit;
				election->failed_member_mask &= ~bit;
				election->answer_times[sender] = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
				// A matching proposal counts as agreement. A better proposal replaces the whole map.
				if (same)
				{
					if (session_peer_map_set_connected(map, remote, true))
						election->selection_time = network_clock_now();
				}
				else if (better)
				{
					memcpy(&election->map, received, sizeof(received));
					election->selected_host_index = selected;
					election->selection_time = network_clock_now();
					session_peer_map_set_connected(map, local, true);
				}
				result = true;
			}
			if (!same && !better)
			{
				if (session_peer_map_set_connected(map, remote, false))
					election->selection_time = network_clock_now();
			}
		}
	}
	if (acknowledge)
	{
		s_session_id id = *(s_session_id *)&session->session_id_low;
		if (session->member_states[sender].has_channel)
		{
			if (session->observer->channels[session->member_states[sender].channel_index].state == _network_observer_channel_state_established)
				network_observer_send_message(session->observer, session->owner_index, session->member_states[sender].channel_index, false,
					_network_message_type_host_reestablish, sizeof(id), &id);
			network_observer_send_message(session->observer, session->owner_index, session->member_states[sender].channel_index, true,
				_network_message_type_host_reestablish, sizeof(id), &id);
		}
		session->member_states[sender].last_membership_version = NONE;
		session->member_states[sender].last_parameters_version = NONE;
		session->member_states[sender].needs_reestablishment = true;
		if (session->state == _network_session_state_host_handoff)
			network_session_clear_peer(session, sender);
	}
	if (!result)
	{
		if (silent)
		{
			result = true;
		}
		else
		{
			/* The empty branch matches the original's code. */
			do {} while (false);
		}
	}
	return result;
}
#pragma inline_depth()

// The peer installs the host's settings and confirms a mode change if asked.
// An invalid update has the same effect as losing the host.
// @retail 0x5d9e0
bool __stdcall network_session_handle_parameters_update(c_network_game_session *session, const void *message)
{
	const s_message_parameters_update *update = (const s_message_parameters_update *)message;
	byte parameters[sizeof(s_session_parameters_snapshot)];
	bool result = network_session_merge_parameters_update(session, (const byte *)message, parameters);
	if (result)
	{
		memcpy(&session->update_count, parameters, sizeof(parameters));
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

// The host sends changes only if the last version sent to the peer matches the saved roster.
// Otherwise it sends a full roster. During a host transition it saves the roster but defers sending.
// @retail 0x62640
void network_session_send_membership_updates(c_network_game_session *session)
{
	dword delta_mask = 0;
	dword full_mask = 0;
	byte delta[sizeof(s_membership_update)];
	byte full[sizeof(s_membership_update)];
	for (long i = 0; i < session->member_count; i++)
	{
		s_network_session_member_state *state = &session->member_states[i];
		if (state->has_channel && !state->needs_reestablishment &&
			session->observer->channels[state->channel_index].state == _network_observer_channel_state_established &&
			state->last_membership_version != session->membership_version)
		{
			long channel = state->channel_index;
			s_network_observer *observer = session->observer;
			long sequence = state->last_membership_version;
			long owner = session->owner_index;
			if (network_observer_channel_must_wait(observer, owner, channel, _network_message_type_membership_update))
				network_observer_mark_message(observer, owner, channel, _network_message_type_membership_update);
			else if (session->state != _network_session_state_host_transition)
			{
				if (sequence != NONE && sequence == session->baseline_membership_version)
					delta_mask |= 1 << i;
				else
					full_mask |= 1 << i;
			}
		}
	}
	if (full_mask)
		network_session_build_membership_update(session, (const byte *)&session->membership_version, 0, full);
	if (delta_mask)
		network_session_build_membership_update(session, (const byte *)&session->membership_version, (const byte *)&session->baseline_membership_version, delta);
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
		network_session_send_to_member(session, j, _send_on_channel, _network_message_type_membership_update, sizeof(s_membership_update), message);
	}
	memcpy(&session->baseline_membership_version, &session->membership_version, sizeof(s_network_session_membership));
}

// The settings have their own version. A peer can receive a full copy of the settings
// even when it needs only the changes to the roster.
// @retail 0x627e0
void network_session_send_parameters_updates(c_network_game_session *session)
{
	dword delta_mask = 0;
	dword full_mask = 0;
	byte delta[sizeof(s_message_parameters_update)];
	byte full[sizeof(s_message_parameters_update)];
	for (long i = 0; i < session->member_count; i++)
	{
		s_network_session_member_state *state = &session->member_states[i];
		if (state->has_channel && !state->needs_reestablishment &&
			session->observer->channels[state->channel_index].state == _network_observer_channel_state_established &&
			state->last_parameters_version != session->update_count)
		{
			long channel = state->channel_index;
			s_network_observer *observer = session->observer;
			long sequence = state->last_parameters_version;
			long owner = session->owner_index;
			if (network_observer_channel_must_wait(observer, owner, channel, _network_message_type_parameters_update))
				network_observer_mark_message(observer, owner, channel, _network_message_type_parameters_update);
			else if (session->state != _network_session_state_host_transition)
			{
				if (sequence != NONE && sequence == session->baseline_parameters_version)
					delta_mask |= 1 << i;
				else
					full_mask |= 1 << i;
			}
		}
	}
	if (full_mask)
		network_session_build_parameters_update(session, (const byte *)&session->update_count, NULL, full);
	if (delta_mask)
		network_session_build_parameters_update(session, (const byte *)&session->update_count, (const byte *)&session->baseline_parameters_version, delta);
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
		state->last_parameters_version = session->update_count;
		network_session_send_to_member(session, j, _send_on_channel, _network_message_type_parameters_update, sizeof(s_message_parameters_update), message);
	}
	memcpy(&session->baseline_parameters_version, &session->update_count, sizeof(s_session_parameters_snapshot));
}

PRIVATE __forceinline bool session_transition_has_timed_out(s_network_session_transition_data *transition)
{
	long start_time = transition->start_time;
	return network_session_time_now() - start_time >= g_network_configuration.host_transition_time;
}

// The new host waits for peers to answer or for the transition to time out. It removes
// departing and unresponsive peers before sending the remaining members a fresh roster and settings.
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
		dword remove = (((1u << session->member_count) - 1) & ~transition->ready_mask) | transition->leaving_mask;
		network_session_enter_state_hosting(session);
		if (remove)
		{
			for (long i = session->member_count - 1; i >= 0; i--)
				if (i != session->local_member_index && (remove & (1 << i)))
					network_session_disband_member(session, i);
		}
		network_session_send_membership_updates(session);
		network_session_send_parameters_updates(session);
		if (leave)
			session->leave(false);
		else if (find_better_host)
			network_session_host_leave(session, false, NONE);
	}
}

// The peer moves members and channels to their new indices and updates each player's member index.
// A mismatched base version counts as a lost host. An inconsistent roster closes the session.
// @retail 0x5cb80
bool __stdcall network_session_handle_membership_update(c_network_game_session *session, const void *message)
{
	const s_membership_update *update = (const s_membership_update *)message;
	bool result = update->base_version == NONE || update->base_version == session->membership_version;
	if (result)
	{
		s_network_session_membership previous;
		memcpy(&previous, &session->membership_version, sizeof(previous));
		s_network_session_member_state previous_states[MAXIMUM_PLAYERS_PER_SESSION];
		memcpy(previous_states, session->member_states, sizeof(previous_states));
		session->membership_version = update->update_version;
		session->membership_change_count++;
		dword added = 0;
		dword moved = 0;
		dword removed = 0;
		dword retained = 0;
		long old_to_new[MAXIMUM_PLAYERS_PER_SESSION];
		memset(old_to_new, NONE, sizeof(old_to_new));
		if (update->base_version != NONE)
			for (long member_index = 0; member_index < session->member_count; member_index++)
				old_to_new[member_index] = member_index;
		long i;
		long count = update->member_change_count;
		// Mapping the indices before moving records lets a new member reuse a vacated index.
		for (i = 0; result && i < count; i++)
		{
			const s_membership_member_change *change = &update->member_changes[i];
			if (change->previous_member_index == NONE)
			{
				if (change->new_member_index < 0 || change->new_member_index >= MAXIMUM_PLAYERS_PER_SESSION || !change->has_property_update)
				{
					result = false;
					break;
				}
			}
			else if (change->new_member_index == NONE)
			{
				if (update->base_version == NONE || change->previous_member_index < 0 || change->previous_member_index >= previous.member_count ||
					change->has_property_update || memcmp(previous.members[change->previous_member_index].words, change->machine_identity, sizeof(change->machine_identity)) ||
					old_to_new[change->previous_member_index] != change->previous_member_index)
				{
					result = false;
					break;
				}
				old_to_new[change->previous_member_index] = NONE;
			}
			else
			{
				if (update->base_version == NONE || change->previous_member_index < 0 || change->previous_member_index >= previous.member_count ||
					change->new_member_index < 0 || change->new_member_index >= MAXIMUM_PLAYERS_PER_SESSION ||
					memcmp(previous.members[change->previous_member_index].words, change->machine_identity, sizeof(change->machine_identity)) ||
					old_to_new[change->previous_member_index] != change->previous_member_index)
				{
					result = false;
					break;
				}
				old_to_new[change->previous_member_index] = change->new_member_index;
			}
		}
		if (result)
		{
			if (update->base_version != NONE)
				retained = (1 << previous.member_count) - 1;
			for (i = 0; result && i < update->member_change_count; i++)
			{
				const s_membership_member_change *change = &update->member_changes[i];
				bool valid = false;
				if (change->previous_member_index == NONE)
				{
					if (change->new_member_index >= 0 && change->new_member_index < MAXIMUM_PLAYERS_PER_SESSION && change->has_property_update)
					{
						s_session_member *member = &session->members[change->new_member_index];
						bool occupied = false;
						if (update->base_version != NONE)
							for (long j = 0; j < previous.member_count; j++)
								if (old_to_new[j] == change->new_member_index)
									occupied = true;
						if (!occupied)
						{
							memset(member, 0, sizeof(*member));
							member->properties_valid = change->has_valid_properties;
							memcpy(member->words, change->machine_identity, sizeof(change->machine_identity));
							memset(member->player_indices, NONE, sizeof(member->player_indices));
							session_parameters_apply_update(&member->properties, &change->properties);
							added |= 1 << change->new_member_index;
							valid = true;
						}
					}
				}
				else if (change->new_member_index == NONE)
				{
					if (update->base_version != NONE && change->previous_member_index >= 0 && change->previous_member_index < previous.member_count &&
						!change->has_property_update && !memcmp(previous.members[change->previous_member_index].words, change->machine_identity, sizeof(change->machine_identity)))
					{
						removed |= 1 << change->previous_member_index;
						retained &= ~(1 << change->previous_member_index);
						valid = true;
					}
				}
				else
				{
					if (update->base_version != NONE && change->previous_member_index >= 0 && change->previous_member_index < previous.member_count &&
						change->new_member_index >= 0 && change->new_member_index < MAXIMUM_PLAYERS_PER_SESSION)
					{
						const s_session_member *previous_member = &previous.members[change->previous_member_index];
						if (!memcmp(previous_member->words, change->machine_identity, sizeof(change->machine_identity)))
						{
							s_session_member *member = &session->members[change->new_member_index];
							if (change->previous_member_index != change->new_member_index)
								*member = *previous_member;
							if (change->has_property_update)
							{
								member->properties_valid = change->has_valid_properties;
								session_parameters_apply_update(&member->properties, &change->properties);
							}
							if (change->previous_member_index != change->new_member_index)
							{
								old_to_new[change->previous_member_index] = change->new_member_index;
								moved |= 1 << change->new_member_index;
								retained &= ~(1 << change->previous_member_index);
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
		if (result)
		{
			// Member indices must stay consecutive from zero even after a partial update.
			if (update->base_version == NONE)
			{
				count = update->member_change_count;
				if (added == (dword)((1 << count) - 1))
				{
					session->member_count = count;
					for (long previous_index = 0; previous_index < previous.member_count; previous_index++)
					{
						for (long j = 0; j < session->member_count; j++)
							if (!memcmp(previous.members[previous_index].words, session->members[j].words, sizeof(session->members[j].words)))
								old_to_new[previous_index] = j;
						if (old_to_new[previous_index] == NONE)
							removed |= 1 << previous_index;
					}
				}
				else
					result = false;
			}
			else
			{
				dword mask = retained | moved | added;
				long first_free = NONE;
				for (long member_index = 0; member_index < MAXIMUM_PLAYERS_PER_SESSION; member_index++)
				{
					if (mask & (1 << member_index))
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
				if (!(removed & (1 << previous_index)))
					new_to_old[old_to_new[previous_index]] = previous_index;
			for (long previous_index = 0; previous_index < previous.member_count; previous_index++)
				if (removed & (1 << previous_index))
					network_session_member_state_dispose(session, previous_index);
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
					long channel = network_observer_attach_channel(observer, owner, (const XNADDR *)session->members[member_index].words);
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
			if (update->base_version != NONE)
			{
				for (long player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
				{
					if (session->player_mask & (1 << player_index))
					{
						long member = old_to_new[session->players[player_index].member_index];
						if (member == NONE)
						{
							session->player_mask &= ~(1 << player_index);
							session->player_count--;
						}
						else
							session->players[player_index].member_index = member;
					}
				}
			}
		}
		if (result)
		{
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
		if (result)
		{
			if (update->base_version == NONE)
			{
				session->player_count = 0;
				session->player_mask = 0;
				for (long member_index = 0; member_index < session->member_count; member_index++)
				{
					memset(session->members[member_index].player_indices, NONE, sizeof(session->members[member_index].player_indices));
					session->members[member_index].player_count = 0;
				}
			}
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
							change->member_index >= session->member_count || change->local_user_index < 0 || change->local_user_index >= MAXIMUM_PLAYERS_PER_MACHINE ||
							session->members[change->member_index].player_indices[change->local_user_index] != NONE ||
							network_session_find_player(session, id) != NONE)
							result = false;
						else
							network_session_add_player(session, change->member_index, id, player_index, change->local_user_index);
						if (!result)
							break;
					}
					// A successful addition also applies the player's properties.
					case _membership_player_change_update:
					{
						long player_index = change->player_index;
						if (session->player_mask & (1 << player_index))
						{
							s_network_session_player *player = &session->players[player_index];
							player->controller_index = change->controller_index;
							memcpy(player->requested_properties, change->requested_properties, sizeof(player->requested_properties));
							memcpy(player->assigned_properties, change->assigned_properties, sizeof(player->assigned_properties));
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

// Each tick advances the session state before checking for lost channels. Peers keep their
// clocks in sync with the host, which expires reservations and sends roster and settings updates.
// @retail 0x5a090
void network_session_run_state(c_network_game_session *session)
{
	if (session->state != _network_session_state_none && session->state != _network_session_state_disconnected)
	{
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
		if (session->is_session_host())
		{
			network_session_expire_reservations(session);
			if (session->state != _network_session_state_host_handoff && session->state != _network_session_state_disbanding &&
				session->state != _network_session_state_host_transition)
			{
				for (long i = 0; i < session->member_count; i++)
				{
					s_network_session_member_state *member = &session->member_states[i];
					if (member->has_channel && session->observer->channels[member->channel_index].state == _network_observer_channel_state_closed)
						network_session_disband_member(session, i);
				}
			}
		}
		else
		{
			if (SESSION_STATE_IS_LIVE(session->state))
			{
				if (session->observer->channels[session->member_states[session->host_member_index].channel_index].state == _network_observer_channel_state_closed)
					network_session_host_lost(session);
				if (SESSION_STATE_IS_LIVE(session->state))
					network_session_send_time_synchronize(session);
			}
		}
		network_session_request_member_channels(session);
		if (session->is_session_host())
		{
			network_session_send_membership_updates(session);
			network_session_send_parameters_updates(session);
		}
	}
}
