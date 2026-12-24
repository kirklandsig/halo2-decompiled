// @flags /O2 /Gr /arch:SSE
/* The host keeps the session roster and settings in sync as machines join and leave.
   Peers send requests over their channels and apply the host's updates. A host can hand
   the session to a successor, or the remaining peers can elect one if the host disappears. */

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
#include "session_channel_observer.h"
#include "network_message_types.h"
#include "session_states.h"
#include "network_configuration_records.h"

struct s_session_join_request;

/* The listener at session offset 0x78a8 decides who can join and receives departure notices. */
class c_network_session_listener
{
public:
	virtual void join_requested(const s_network_address_and_port *address, const s_session_join_request *request);
	virtual void member_left(const s_session_id *id);
	virtual void session_closed();
	virtual bool player_can_join(const void *identity);
};

struct s_session_summary;
bool session_summary_valid(const s_session_summary *summary);

void network_session_add_player(c_network_game_session *session, long member_index, const XUID *xuid, long player_index, long slot);
void network_session_remove_player(c_network_game_session *session, long player_index);
void network_session_reset_membership(c_network_game_session *session, bool reset_limits);
void network_session_disconnect(c_network_game_session *session, long reason);
void network_session_clear_peer(c_network_game_session *session, long peer_index);
void network_session_remove_player_and_update(c_network_game_session *session, long player_index);
void network_session_reset_7620(c_network_game_session *session);
long network_session_get_open_slot_count(c_network_game_session *session);
void network_session_enter_state_5(c_network_game_session *session);
struct s_reservation;
struct s_reservation_session;
bool network_session_find_reservation(s_reservation_session *session, const void *identity, s_reservation **reservation_out);

/* The session and its channel observer share an entry in the transport registry. */
struct s_xnet_registry_entry
{
	bool valid;
	bool host;
	byte unknown2[2];
	long local;
	XNKID kid;
	XNKEY key;
};

bool transport_security_create_key(long local, long index, bool online);
bool transport_security_register_key(long index, long local, bool host, const XNKID *kid, const XNKEY *key);
bool transport_security_resolve_address(const s_network_address_and_port *address, long local, long *index_out, XNKID *kid_out, XNKEY *key_out, XNADDR *xnaddr_out);

void network_observer_request_channel(s_network_observer *observer, long index);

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
				if (state != 5 && state != 6 && state != 7 && state != 8)
				{
					// The unused state copies match the original's code.
					volatile long unused = state;
					if (network_session_has_begun_leaving(session) || session->membership_version == NONE)
						continue;
					if (((state > 2 && state <= 8) || state == 1) &&
						!session->members[i].properties_valid)
						continue;
				}
				long channel = member->channel_index;
				if (session->observer->channels[channel].state != 1)
					network_observer_request_channel(session->observer, channel);
			}
		}
	}
}

/* The six bytes at offset 0xa of a member's identity identify the machine. */
struct s_session_machine_address
{
	byte data[6];
};

/* A peer uses this 0x59c-byte request to tell the host which session settings to change. */
struct s_network_message_parameters_request
{
	s_session_id session_id;
	bool change_mode;
	byte unknown09[3];
	long mode;
	bool change_language;
	byte unknown11[3];
	long language;
	bool change_value498c;
	byte unknown19[3];
	long privacy;
	bool change_value49a4;
	byte unknown21[3];
	long lobby_type;
	bool change_value49c4;
	bool game_end_requested;
	bool change_value49c8;
	byte unknown2b;
	long matchmaking_list_index;
	bool change_flag49fc;
	bool matchmaking_stop_requested;
	bool change_value49f8;
	byte unknown33;
	long lobby_status;
	bool change_summary;
	bool summary_valid;
	byte unknown3a[2];
	byte summary[0x308];
	bool change_value4d08;
	byte unknown345[3];
	long campaign_id;
	long map_id;
	char string4d10[0x80];
	bool change_value4dac;
	byte unknown3d1[3];
	long session_kind;
	bool change_data4db0;
	byte unknown3d9[3];
	byte multiplayer_rules[0x130];
	bool change_name;
	byte unknown50d;
	wchar_t name[32];
	bool change_value49a1;
	byte leader_is_editing;
	bool change_value5dd0;
	byte unknown551;
	short challenge_level;
	bool change_data5ddc;
	bool data5ddc_valid;
	byte unknown556[2];
	dword destination[0x11];
};

/* The 0xb0-byte add request pairs a local slot with the player's identity and initial settings. */
struct s_network_message_player_add
{
	s_session_id session_id;
	long slot;
	dword identity[3];
	long controller_index;
	byte properties[0x90];
	long voice_flags;
};

/* The 0xa4-byte properties message identifies an existing player by local slot. */
struct s_network_message_player_properties
{
	s_session_id session_id;
	long slot;
	long controller_index;
	byte properties[0x90];
	long voice_flags;
};

/* A removal needs only the session ID and local slot, 0xc bytes in all. */
struct s_network_message_player_remove
{
	s_session_id session_id;
	long slot;
};

/* The 0xd0-byte peer report includes the machine's map progress and connection quality. */
struct s_network_message_peer_properties
{
	s_session_id session_id;
	byte properties[0xc8];
};

/* Transferring leadership and booting a machine use the same 0x2c-byte message. */
struct s_network_message_peer_identity
{
	s_session_id session_id;
	s_session_member_identity identity;
};

/* In the 0x20-byte countdown message, mode 1 uses the last 12 bytes for the delaying player's ID. */
struct s_network_message_countdown_timer
{
	s_session_id session_id;
	bool start;
	byte unknown09[3];
	long countdown;
	long mode;
	long time[3];
};

/* A member's validity flag precedes the properties received from its machine. */
struct s_session_member_properties
{
	bool valid;
	byte unknown01[3];
	byte data[0xc8];
};

static inline long network_session_time_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

static inline s_session_member_properties *session_member_properties(c_network_game_session *session, long member_index)
{
	return (s_session_member_properties *)((byte *)&session->members[member_index] + 0x24);
}

long network_session_find_member_by_channel(c_network_game_session *session, long channel_index);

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
long network_session_find_member_by_machine(c_network_game_session *session, const s_session_machine_address *address)
{
	long result = NONE;

	if (session->state && session->membership_version != NONE)
	{
		for (long i = 0; i < session->member_count; i++)
		{
			s_session_machine_address machine = *(s_session_machine_address *)((byte *)session->members[i].words + 0xa);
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
long network_session_find_player(c_network_game_session *session, const dword *identity)
{
	long result = NONE;

	if (session->state && session->membership_version != NONE)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if ((session->player_mask & (1 << i)) && memcmp(identity, &session->players[i], 12) == 0)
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

	if (session_state_is_live(session) || session->state == 1)
	{
		if (!session->is_session_host())
		{
			long channel_index = network_observer_find_channel(session->observer, session->owner_index, remote_index);
			long member_index = network_session_find_member_by_channel(session, channel_index);
			if (member_index != NONE && member_index == session->member_index)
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
		// The scan for another pending acknowledgement has no effect, as in the original code.
		long i = 0;
		const byte *ack_flag = (const byte *)session->member_states + 2;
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
		s_xnet_registry_entry *entry = &(*(s_xnet_registry_entry (*)[8])g_transport_and_bandwidth_globals.key_registry)[session->key_index];
		if (entry->valid)
		{
			XNetUnregisterKey(&entry->kid);
			entry->valid = false;
		}
		session->observer->owners[session->owner_index].key_index = NONE;
		memset(&session->session_id_low, 0, 8);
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
	network_observer_set_owner_key(session->observer, session->owner_index, session->key_index, session->session_key, (const s_network_session_id *)&session->session_id_low, local);
	if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
		XNetQosListen((XNKID *)&session->session_id_low, 0, 0, 0, XNET_QOS_LISTEN_ENABLE);
}

// The old key is released even if creation fails. Mode 2 requests an online key.
// @retail 0x5fa30
bool network_session_create_key(c_network_game_session *session, long local, long mode)
{
	bool result = false;

	network_session_release_key(session);
	if (transport_security_create_key(local, session->key_index, mode == 2))
	{
		s_xnet_registry_entry *entry = &(*(s_xnet_registry_entry (*)[8])g_transport_and_bandwidth_globals.key_registry)[session->key_index];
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
bool network_session_join_key(c_network_game_session *session, long mode, const XNKID *kid, const XNKEY *key, long local)
{
	// The unused read of the mode matches the original's code.
	const long *mode_reference = &mode;
	long mode_value = *mode_reference;
	(void)mode_value;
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
void network_session_add_member(c_network_game_session *session, long member_index, const s_session_member_identity *identity, bool connected, long channel_index, const s_session_id *id)
{
	s_session_member *member = &session->members[member_index];
	session->member_count++;
	memset(member, 0, sizeof(*member));
	wide_string_copy_bounded(member->properties.name, L"", 16);
	wide_string_copy_bounded(member->properties.description, L"", 32);
	member->properties.map_load_status = 0;
	member->properties.map_load_percent = 0;
	memset(member->player_indices, NONE, sizeof(member->player_indices));
	member->properties.downstream_bandwidth = 0;
	member->properties.estimated_bandwidth = 0;
	member->properties.address_translation_mode = 0;
	for (long i = 0; i < 16; i++)
		((long *)member->properties.hopper_map_status)[i] = 0;
	member->properties.online_round_status = 0;
	*(s_session_member_identity *)member->words = *identity;
	if (id)
		member->id = *id;
	network_session_member_state_initialize(session, member_index, connected, channel_index);
}

// Mode 0 uses the member's channel. Mode 1 sends out of band. Mode 2 sends out of band
// and also uses the channel if it is established (state 7).
// @retail 0x62d20
void network_session_send_to_member(c_network_game_session *session, long member_index, long mode, long message_type, long message_size, void *message)
{
	s_network_session_member_state *state = &session->member_states[member_index];

	if (state->has_channel)
	{
		if (mode == 0 || mode == 2 && session->observer->channels[state->channel_index].state == 7)
			network_observer_send_message(session->observer, session->owner_index, state->channel_index, false, message_type, message_size, message);
		if (mode == 1 || mode == 2)
			network_observer_send_message(session->observer, session->owner_index, state->channel_index, true, message_type, message_size, message);
	}
}

// @retail 0x62da0
void network_session_send_to_members(c_network_game_session *session, long mode, long message_type, long message_size, void *message)
{
	for (long i = 0; i < session->member_count; i++)
		network_session_send_to_member(session, i, mode, message_type, message_size, message);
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

	for (short slot = 0; slot < 4; slot++)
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
		if (session->member_index > member_index)
			session->member_index--;
		if (session->current_member > member_index)
			session->current_member--;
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
	if (state != 7 && state != 6 && state != 8)
	{
		s_session_id message = *(s_session_id *)&session->session_id_low;
		network_session_send_to_member(session, member_index, 2, _network_message_type_session_boot, sizeof(message), &message);
		network_session_remove_member(session, member_index);
	}
}

// @retail 0x5fda0
void network_session_disband_member(c_network_game_session *session, long member_index)
{
	s_session_id message = *(s_session_id *)&session->session_id_low;
	network_session_send_to_member(session, member_index, 2, _network_message_type_session_disband, sizeof(message), &message);
	network_session_remove_member(session, member_index);
}

// The host records the old mode and waits for every member with a channel to confirm the new one.
// @retail 0x5a220
void network_session_set_mode(c_network_game_session *session, long mode)
{
	if (session->type != mode)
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
		session->previous_mode = session->type;
		session->is_awaiting_mode_acks = true;
		session->mode_ack_start_time = network_session_time_now();
		session->type = mode;
		session->mode_change_count++;
		session->mode_start_time = network_session_time_now();
		session->update_count++;
		if (!waiting && session->is_awaiting_mode_acks)
			session->is_awaiting_mode_acks = false;
	}
}

struct s_network_message_mode_acknowledge
{
	s_session_id session_id;
	long mode;
	long mode_count;
};

// The change count distinguishes a reply to this change from an old reply for the same mode.
// @retail 0x5a340
bool network_session_handle_mode_acknowledge(c_network_game_session *session, const s_network_message_mode_acknowledge *message, long remote_index)
{
	long channel_index = network_observer_find_channel(session->observer, session->owner_index, remote_index);
	long member_index = network_session_find_member_by_channel_inline(session, channel_index);
	bool result = false;

	if (member_index != NONE && member_index != session->current_member && session->is_awaiting_mode_acks &&
		message->mode_count == session->mode_change_count && message->mode == session->type)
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
void network_session_leave_join_request(c_network_game_session *session);
void network_session_disband(c_network_game_session *session);
void network_session_host_leave(c_network_game_session *session, bool host, long peer_index);
void network_session_close(c_network_game_session *session);

struct s_session_election_refusal
{
	s_session_id session_id;
	long reason;
	byte unknown0c[0x34 - 0xc];
};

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
		case 3:
			network_session_leave_join_request(session);
			break;
		case 1:
			network_session_leave_joining(session);
			break;
		case 5:
		case 7:
			if (immediately)
				network_session_disband(session);
			else if (state == 7)
				session->is_leaving_after_handoff = true;
			else
				network_session_host_leave(session, true, NONE);
			break;
		case 8:
			session->is_leaving_after_handoff = true;
			break;
		case 9:
			if (immediately)
			{
				s_session_election_refusal message;
				memset(&message, 0, sizeof(message));
				message.session_id = *(s_session_id *)&session->session_id_low;
				message.reason = 10;
				network_session_send_to_members(session, 2, _network_message_type_election_refuse, sizeof(message), &message);
				break;
			}
			network_session_close(session);
			break;
		case 10:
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
		session->current_member = NONE;
		session->user_reset_count++;
		memset(session->refused_players, 0, sizeof(session->refused_players));
		session->last_sync_reply_time = NONE;
		session->last_sync_request_time = NONE;
		session->has_clock_offset = false;
		session->is_awaiting_mode_acks = false;
		network_session_release_key(session);
		memset(&session->session_id_low, 0, 8);
		session->has_membership_error = false;
		session->member_index = NONE;
		memset(&session->membership_version, 0, 0x2494);
		session->membership_version = NONE;
		memset(&session->update_count, 0, 0x14b0);
		session->update_count = NONE;
		memset(session->reservations, 0, sizeof(session->reservations));
		session->state = 0;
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
	s_network_session_member_state *state = &session->member_states[session->member_index];

	if (state->has_channel)
		network_observer_send_message(session->observer, session->owner_index, state->channel_index, false, message_type, message_size, message);
}

// Any member can ask to stop matchmaking. The host records the request for the party.
// @retail 0x5a6e0
bool network_session_request_mode_acknowledge(c_network_game_session *session)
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
			request.change_flag49fc = true;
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
			session->members[session->current_member].properties_valid = true;
			session->members[session->current_member].properties = *properties;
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

long network_session_add_local_player(c_network_game_session *session, long member_index, long slot, const dword *identity);

// On the host, success means the slot has a player. A peer can still receive a refusal
// after it submits the request.
// @retail 0x5a880
bool network_session_player_add(c_network_game_session *session, long slot, const dword *identity, long unknown18, const byte *properties, long unknownac)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long player_index = network_session_add_local_player(session, session->current_member, slot, identity);
			if (player_index != NONE)
			{
				s_network_session_player *player = &session->players[player_index];
				player->controller_index = unknown18;
				memcpy(player->requested_properties, properties, sizeof(player->requested_properties));
				player->voice_flags = unknownac;
				result = true;
			}
		}
		else
		{
			s_network_message_player_add message;
			memset(&message, 0, sizeof(message));
			message.session_id = *(s_session_id *)&session->session_id_low;
			message.slot = slot;
			message.identity[0] = identity[0];
			message.identity[1] = identity[1];
			message.identity[2] = identity[2];
			message.controller_index = unknown18;
			memcpy(message.properties, properties, sizeof(message.properties));
			message.voice_flags = unknownac;
			network_session_send_to_host(session, _network_message_type_player_add, sizeof(message), &message);
			result = true;
		}
	}
	return result;
}

// The player requests these settings. The host keeps the properties it assigns separately.
// @retail 0x5a9c0
bool network_session_player_set_properties(c_network_game_session *session, const byte *properties, long slot, long volatile unknown0c, long unknowna0)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			long player_index = session->members[session->current_member].player_indices[slot];
			if (player_index != NONE)
			{
				s_network_session_player *player = &session->players[player_index];
				player->controller_index = unknown0c;
				memcpy(player->requested_properties, properties, sizeof(player->requested_properties));
				player->voice_flags = unknowna0;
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
			message.controller_index = unknown0c;
			message.voice_flags = unknowna0;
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
			long player_index = session->members[session->current_member].player_indices[slot];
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
		if (member_index != NONE && member_index != session->current_member)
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

// If the host is the target, it disconnects with reason 1.
// @retail 0x5ade0
bool network_session_host_boot_member(c_network_game_session *session, long member_index)
{
	bool handled = false;
	if (session->is_session_host())
	{
		if (session->current_member == member_index)
			network_session_disconnect(session, 1);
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
			if (session->leader_index != session->current_member)
			{
				session->leader_index = session->current_member;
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

	if (session->state == 5)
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
			if (state != 7 && state != 6 && state != 8)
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
	if (state == 7 || state == 6 || state == 8)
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
bool network_session_players_fit(c_network_game_session *session, long count, const dword *identities, bool ignore_reservations)
{
	long reserved = 0;

	if (!ignore_reservations)
	{
		for (long i = 0; i < count; i++)
		{
			if (network_session_find_reservation((s_reservation_session *)session, &identities[i * 3], 0))
				reserved++;
		}
	}

	long pending = 0;
	s_network_session_reservation *reservation = session->reservations;
	s_network_session_reservation *end = reservation + MAXIMUM_PLAYERS_PER_SESSION;
	for (; reservation < end; reservation++)
	{
		if (reservation->active && !reservation->joined)
			pending++;
	}
	return count <= session->max_player_count - session->player_count - pending + reserved;
}
#pragma inline_depth()

// @retail 0x5b150
long network_session_get_language(c_network_game_session *session)
{
	long result = get_current_language();
	if (session->state > 2 && session->state <= 8)
		result = session->language;
	return result;
}

// @retail 0x5b180
long network_session_get_maximum_players(c_network_game_session *session)
{
	long result = MAXIMUM_PLAYERS_PER_SESSION;
	if (session->state > 2 && session->state <= 8)
		result = session->max_player_count;
	return result;
}

// The caller gets a copy of the destination the party should join, if the host has supplied one.
// @retail 0x5b1a0
bool network_session_get_data5ddc(c_network_game_session *session, s_parameters_part *data)
{
	bool result = false;
	if (session->state > 2 && session->state <= 8 && session->has_join_destination)
	{
		memcpy(data, session->join_destination, sizeof(session->join_destination));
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
bool network_session_parameters_set_value49a4(c_network_game_session *session, long value)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
			session->lobby_mode = value;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_value49a4 = true;
			request.lobby_type = value;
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
		request.change_value49c4 = result;
		request.game_end_requested = result;
		network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
	}
	return result;
}

// The leader can request the end of the current game.
// @retail 0x5b3a0
bool network_session_parameters_set_value49c4(c_network_game_session *session)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
		result = network_session_request_game_end(session);
	return result;
}

// The leader selects the matchmaking playlist by index.
// @retail 0x5b490
bool network_session_parameters_set_value49c8(c_network_game_session *session, long value)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
			session->matchmaking_list_index = value;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_value49c8 = true;
			request.matchmaking_list_index = value;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// The leader can clear the lobby status. The supplied value is ignored.
// @retail 0x5b570
bool network_session_parameters_set_value49f8(c_network_game_session *session, long unused_value)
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
			request.change_value49f8 = true;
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
					request.summary_valid = true;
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
bool network_session_parameters_set_value4d08(c_network_game_session *session, long value4d08, long value4d0c, const char *string)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->campaign_id = value4d08;
			session->map_id = value4d0c;
			string_copy_bounded(session->string4d10, string, sizeof(session->string4d10));
			session->update_count++;
			return true;
		}
		s_network_message_parameters_request request;
		parameters_request_initialize(session, &request);
		request.change_value4d08 = true;
		request.campaign_id = value4d08;
		request.map_id = value4d0c;
		string_copy_bounded(request.string4d10, string, sizeof(request.string4d10));
		network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		result = true;
	}
	return result;
}

// The simulation kind determines which simulation mode each machine uses when the game starts.
// @retail 0x5b8e0
bool network_session_parameters_set_value4dac(c_network_game_session *session, long value)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
			session->simulation_kind = value;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_value4dac = true;
			request.session_kind = value;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

struct s_session_data4db0
{
	long unknown00;
	byte unknown04[0x40];
	long game_type;
	byte unknown48[0x130 - 0x48];
};

// A missing ruleset or a game type of zero clears the multiplayer rules.
// @retail 0x5b9d0
bool network_session_parameters_set_data4db0(c_network_game_session *session, const s_session_data4db0 *data)
{
	s_session_data4db0 value;
	bool result = false;

	if (data && data->game_type)
		value = *data;
	else
		memset(&value, 0, sizeof(value));
	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
			memcpy(session->multiplayer_rules, &value, sizeof(value));
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_data4db0 = true;
			memcpy(request.multiplayer_rules, &value, sizeof(value));
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// The first byte tells the other members whether the leader is editing the settings.
// @retail 0x5bb20
bool network_session_parameters_set_value49a1(c_network_game_session *session, const byte *value)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->leader_is_editing[0] = *value;
			session->update_count++;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_value49a1 = true;
			request.leader_is_editing = *value;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// A campaign difficulty of NONE selects multiplayer when the game starts.
// @retail 0x5bc10
bool network_session_parameters_set_value5dd0(c_network_game_session *session, short value)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
			session->selected_difficulty = value;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_value5dd0 = true;
			request.challenge_level = value;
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
bool network_session_parameters_set_value498c(c_network_game_session *session, long value)
{
	bool result = false;

	if (session_state_is_live(session) && network_session_local_is_leader(session))
	{
		if (session->is_session_host())
		{
			session->update_count++;
			session->privacy = value;
		}
		else
		{
			s_network_message_parameters_request request;
			parameters_request_initialize(session, &request);
			request.change_value498c = true;
			request.privacy = value;
			network_session_send_to_host(session, _network_message_type_parameters_request, sizeof(request), &request);
		}
		result = true;
	}
	return result;
}

// Only a request credited to the leader can start or stop the countdown. Other members can delay it.
// The countdown is in seconds. Mode 1 records the delaying player's identity.
// @retail 0x5df30
bool network_session_set_countdown(c_network_game_session *session, bool start, long countdown, long mode, long member_index, const long *time)
{
	bool apply = false;
	bool changed = false;

	if (member_index != session->leader_index)
		start = session->is_countdown_active;
	if (session->countdown_mode && session->delay_start_time > countdown)
	{
		session->countdown_mode = 0;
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
			if (mode == 1)
			{
				memcpy(session->delaying_player_id, time, sizeof(session->delaying_player_id));
				session->update_count++;
				return true;
			}
		}
		else
		{
			session->countdown_mode = 0;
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
			network_session_set_countdown(session, false, 0, 0, session->leader_index, 0);
			result = true;
		}
	}
	return result;
}

// For a delay in mode 1, time points to the player's 12-byte identity.
// @retail 0x5bf10
bool network_session_start_countdown(c_network_game_session *session, bool start, long countdown, long mode, const long *time)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			network_session_set_countdown(session, start, countdown, mode, session->current_member, time);
		}
		else
		{
			s_network_message_countdown_timer message;
			memset(&message, 0, sizeof(message));
			message.session_id = *(s_session_id *)&session->session_id_low;
			message.start = start;
			message.countdown = countdown;
			message.mode = mode;
			if (mode == 1)
			{
				message.time[0] = time[0];
				message.time[1] = time[1];
				message.time[2] = time[2];
			}
			network_session_send_to_host(session, _network_message_type_countdown_timer, sizeof(message), &message);
		}
		result = true;
	}
	return result;
}

// @retail 0x5c190
bool network_session_id_differs(c_network_game_session *session, const s_parameters_part *part)
{
	bool result = true;

	if (session->state && part)
	{
		if (memcmp(part->session_id, &session->session_id_low, sizeof(part->session_id)) == 0)
			result = false;
	}
	return result;
}

// The leader can direct the party to another session or clear the destination with a null pointer.
// The current session cannot be its own destination.
// @retail 0x5c010
bool network_session_parameters_set_data5ddc(c_network_game_session *session, const s_parameters_part *data)
{
	bool result = false;
	if (session_state_is_live(session))
	{
		if (!data || network_session_id_differs(session, data))
		{
			if (network_session_local_is_leader(session))
			{
				if (session->is_session_host())
				{
					if (!data)
					{
						session->has_join_destination = false;
						memset(session->join_destination, 0, sizeof(session->join_destination));
					}
					else
					{
						session->has_join_destination = true;
						memcpy(session->join_destination, data, sizeof(session->join_destination));
					}
					session->update_count++;
				}
				else
				{
					s_network_message_parameters_request request;
					parameters_request_initialize(session, &request);
					request.change_data5ddc = true;
					if (data)
					{
						request.data5ddc_valid = true;
						memcpy(request.destination, data, sizeof(request.destination));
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
bool network_session_host_set_id49f0(c_network_game_session *session, const s_session_id *id)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			session->has_round_id = id != 0;
			if (session->has_round_id)
			{
				session->round_id_low = id->a;
				session->round_id_high = id->b;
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
bool network_session_host_clear_flag49fc(c_network_game_session *session)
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
bool network_session_host_set_value49f8(c_network_game_session *session, long value)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			if (session->lobby_status_code != value)
			{
				session->lobby_status_code = value;
				session->update_count++;
			}
			result = true;
		}
	}
	return result;
}

// The host publishes the progress of the search or the wait for more players.
// @retail 0x5c2e0
bool network_session_host_set_data49cc(c_network_game_session *session, const dword *data)
{
	bool result = false;

	if (session_state_is_live(session))
	{
		if (session->is_session_host())
		{
			if (memcmp(data, session->matchmaking_progress, sizeof(session->matchmaking_progress)) != 0)
			{
				memcpy(session->matchmaking_progress, data, sizeof(session->matchmaking_progress));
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
bool network_session_host_set_data5ddc(c_network_game_session *session, const s_parameters_part *data)
{
	bool result = false;
	if (session_state_is_live(session) && session->is_session_host())
	{
		if (!data || network_session_id_differs(session, data))
		{
			if (!data)
			{
				session->has_join_destination = false;
				memset(session->join_destination, 0, sizeof(session->join_destination));
			}
			else
			{
				session->has_join_destination = true;
				memcpy(session->join_destination, data, sizeof(session->join_destination));
			}
			session->update_count++;
			result = true;
		}
	}
	return result;
}

bool network_session_channel_is_host_address(c_network_game_session *session, const s_network_address_and_port *address);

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
		if ((session_state > 2 && session_state <= 8) || session_state == 1)
		{
			long member_index = network_session_find_member_by_address(session, address);
			if (member_index != NONE && (long)member_index != session->current_member && member_index == session->member_index)
				result = true;
		}
	}
	return result;
}
#pragma inline_depth()

// Clock messages use type 0x18 and occupy 0x1c bytes. The peer sends a request (0) and the host
// returns a reply (1). The four timestamps are the peer's send and receive times followed by
// the host's receive and send times, all in milliseconds.
struct s_session_clock_exchange
{
	s_session_id session_id;
	long times[4];
	word type;
	byte unknown1a[2];
};

long network_clock_elapsed(long time);

// The peer refreshes its clock offset periodically. A separate retry interval limits requests
// while the peer waits for the host's reply.
// @retail 0x62990
void network_session_send_time_synchronize(c_network_game_session *session)
{
	s_network_session_member_state *member = &session->member_states[session->member_index];
	if (session->observer->channels[member->channel_index].state == 7 && !network_session_has_begun_leaving(session))
	{
		long last_reply = session->last_sync_reply_time;
		if (last_reply == NONE || network_session_time_now() - last_reply > g_network_configuration.clock_sync_refresh_time)
		{
			if (session->last_sync_request_time == NONE || network_clock_elapsed(session->last_sync_request_time) > g_network_configuration.clock_sync_retry_time)
			{
				s_session_clock_exchange message;
				memset(&message, 0, sizeof(message));
				message.type = 0;
				message.session_id = *(s_session_id *)&session->session_id_low;
				memset(message.times, 0xff, 8);
				memset(message.times + 2, 0xff, 8);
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
	long now = network_session_time_now();
	session->user_reset_count++;
	memset(session->refused_players, 0, sizeof(session->refused_players));
	memset(&session->last_sync_reply_time, 0xff, sizeof(session->last_sync_reply_time));
	memset(&session->last_sync_request_time, 0xff, sizeof(session->last_sync_request_time));
	memset(&session->state_payload, 0, SESSION_STATE_DATA_SIZE);
	session->state_payload = now;
	session->state = 3;
	network_session_send_time_synchronize(session);
}

// The host echoes the request. The peer averages the two time differences to estimate
// the offset between its clock and the host's session clock.
// @retail 0x5e030
bool __stdcall network_session_handle_time_synchronize(const s_session_id *data, c_network_game_session *session, const s_network_address_and_port *address)
{
	const s_session_clock_exchange *message = (const s_session_clock_exchange *)data;
	bool result = false;

	if (session_state_is_live(session) || session->state == 1)
	{
		if (session->is_session_host())
		{
			long member_index = network_session_find_member_by_address(session, address);
			if (member_index != NONE && member_index != session->current_member && message->type == 0 && !network_session_has_begun_leaving(session))
			{
				s_session_clock_exchange reply = *message;
				reply.type = 1;
				network_message_of_band_queue(session->out_of_band_sender, (long)address, _network_message_type_time_synchronize, sizeof(reply), &reply);
				result = true;
			}
		}
		else if (network_session_address_is_peer(session, address) && message->type == 1)
		{
			const long &first = message->times[2] - message->times[0];
			const long &second = message->times[3] - message->times[1];
			session->clock_offset_ticks = (first + second) / 2;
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
			if ((session->player_mask & (1 << i)) && network_session_find_player(other, (const dword *)&session->players[i]) == NONE)
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

/* State 1 keeps the host address and the request to resend while joining. */
struct s_session_state_joining_data
{
	long host_channel_index;
	s_session_member_identity host_identity;
	s_network_address_and_port host_address;
	s_session_remote remote;
	long time;
	long channel_connected_time;
	long request_count;
	long request_time;
};

/* State 2 keeps the original join nonce so the host can identify a cancellation. */
struct s_session_state_leaving_join_data
{
	s_session_member_identity host_identity;
	s_network_address_and_port host_address;
	s_session_member_identity key;
	long nonce[2];
	long join_time;
	long time;
	long last_send_time;
};

/* State 4 tracks leave requests from a peer that already joined. */
struct s_session_state_leaving_data
{
	long time;
	long last_request_time;
};

/* In state 7 the host chooses a successor. The leave flag records a planned departure. */
struct s_session_state_host_leaving_data
{
	bool leave;
	byte unknown01[3];
	dword peer_mask;
	long time;
	long selected_host_index;
	byte unknown10[0x24 - 0x10];
};

static inline s_session_state_joining_data *session_state_joining(c_network_game_session *session)
{
	return (s_session_state_joining_data *)&session->state_payload;
}

static inline bool transport_address_match(const s_network_address_and_port *a, const s_network_address_and_port *b)
{
	short length = a->address_length < b->address_length ? a->address_length : b->address_length;
	return a->address_length > 0 && a->address_length == b->address_length && memcmp(a, b, length) == 0;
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

	if (session->state == 1)
		result = transport_addresses_equal(address, &((s_session_state_joining_data *)&session->state_payload)->host_address);
	return result;
}

// @retail 0x5c940
bool network_session_address_is_leaving_host(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;

	if (session->state == 2)
		result = transport_addresses_equal(address, &((s_session_state_leaving_join_data *)&session->state_payload)->host_address);
	return result;
}

// A repeated request for the same player returns the existing index. A different player
// in that slot leaves before the host checks whether the replacement can join.
// @retail 0x60000
long network_session_add_local_player(c_network_game_session *session, long member_index, long slot, const dword *identity)
{
	long player_index = session->members[member_index].player_indices[slot];

	if (player_index != NONE)
	{
		if (memcmp(&session->players[player_index], identity, 12) == 0)
			return player_index;
		network_session_remove_player(session, player_index);
		session->membership_version++;
		session->membership_change_count++;
		player_index = NONE;
	}
	if (network_session_find_player(session, identity) == NONE &&
		(!session->listener || session->listener->player_can_join(identity)))
	{
		s_reservation *reservation;
		if (network_session_find_reservation((s_reservation_session *)session, identity, &reservation) || network_session_get_open_slot_count(session) > 0)
		{
			for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
			{
				if (!(session->player_mask & (1 << i)))
				{
					player_index = i;
					break;
				}
			}
			network_session_add_player(session, member_index, (const XUID *)identity, player_index, slot);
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
	s_session_state_leaving_join_data data;

	memset(&data, 0, sizeof(data));
	data.host_identity = session_state_joining(session)->host_identity;
	data.host_address = session_state_joining(session)->host_address;
	data.key = *(s_session_member_identity *)session_state_joining(session)->remote.member_identity;
	data.nonce[0] = *(long *)&session_state_joining(session)->remote.unknown14d[0x180 - 0x14d];
	data.nonce[1] = *(long *)&session_state_joining(session)->remote.unknown14d[0x184 - 0x14d];
	data.join_time = session_state_joining(session)->time;
	data.time = network_session_time_now();
	network_session_reset_7620(session);
	memset(&session->update_count, 0, 0x14b0);
	session->update_count = NONE;
	memset(&session->membership_version, 0, 0x2494);
	session->membership_version = NONE;
	session->member_index = NONE;
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (session->member_states[i].is_initialized)
			network_session_member_state_dispose(session, i);
	}
	memset(&session->current_member, 0xff, sizeof(session->current_member));
	network_session_enter_state_with_data(session, 2, &data, sizeof(data));
	network_session_update_leaving_join(session);
}

// An established peer enters state 4 and sends its first leave request immediately.
// @retail 0x61330
void network_session_leave_join_request(c_network_game_session *session)
{
	s_session_state_leaving_data data;

	memset(&data, 0, sizeof(data));
	data.time = network_session_time_now();
	data.last_request_time = NONE;
	network_session_enter_state_with_data(session, 4, &data, sizeof(data));
	network_session_update_leaving(session);
}

// The send call stays separate to match the original's code.
#pragma inline_depth(0)
// The host notifies its peers now and closes the session on the next tick.
// @retail 0x61450
void network_session_disband(c_network_game_session *session)
{
	s_session_id message = *(s_session_id *)&session->session_id_low;
	network_session_send_to_members(session, 2, _network_message_type_session_disband, sizeof(message), &message);
	memset(&session->state_payload, 0, SESSION_STATE_DATA_SIZE);
	session->state = 6;
}
#pragma inline_depth()

// A peer index of NONE lets the host consider every other member as a successor.
// A host with no peers can disband immediately if it wants to leave.
// @retail 0x614a0
void network_session_host_leave(c_network_game_session *session, bool leave, long peer_index)
{
	if (session->member_count > 1)
	{
		s_session_state_host_leaving_data data;
		memset(&data, 0, sizeof(data));
		data.leave = leave;
		data.selected_host_index = NONE;
		data.time = network_session_time_now();
		if (peer_index == NONE)
			data.peer_mask = ((1 << session->member_count) - 1) & ~(1 << session->current_member);
		else
			data.peer_mask = 1 << peer_index;
		network_session_enter_state_with_data(session, 7, &data, sizeof(data));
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

struct s_network_message_join_abort
{
	s_session_id session_id;
	long nonce[2];
};

// @retail 0x623e0
void network_session_update_leaving_join(c_network_game_session *session)
{
	s_session_state_leaving_join_data *data = (s_session_state_leaving_join_data *)&session->state_payload;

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
	s_session_state_leaving_data *data = (s_session_state_leaving_data *)&session->state_payload;
	long last_request_time = data->last_request_time;

	if (last_request_time == NONE || network_session_time_since(last_request_time) > g_network_configuration.leave_request_retry_time)
	{
		s_session_id message = *(s_session_id *)&session->session_id_low;
		network_session_send_to_member(session, session->member_index, 2, _network_message_type_leave_session, sizeof(message), &message);
		data->last_request_time = network_session_time_now();
	}
}

// @retail 0x618d0
void network_session_update_leaving_join_timeout(c_network_game_session *session)
{
	s_session_state_leaving_join_data *data = (s_session_state_leaving_join_data *)&session->state_payload;

	if (network_session_time_since(data->time) > g_network_configuration.join_abort_wait_time)
		network_session_close(session);
	else
		network_session_update_leaving_join(session);
}

// @retail 0x61910
void network_session_update_leaving_timeout(c_network_game_session *session)
{
	s_session_state_leaving_data *data = (s_session_state_leaving_data *)&session->state_payload;

	if (network_session_time_since(data->time) > g_network_configuration.leave_request_wait_time)
		network_session_close(session);
	else
		network_session_update_leaving(session);
}

void network_session_enter_state_9(c_network_game_session *session);

static __forceinline bool network_session_state_is_host_local(long state)
{
	bool result = false;
	if (state == 5 || state == 6 || state == 7 || state == 8)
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
	case 2:
		network_session_close(session);
		return;
	case 3:
		break;
	case 4:
		network_session_close(session);
		return;
	case 5:
		break;
	case 6:
		network_session_close(session);
		return;
	case 7:
	case 8:
		if (session->is_leaving_after_handoff)
		{
			network_session_close(session);
			return;
		}
		break;
	}
	if (state > 2 && state <= 8 && !network_session_state_is_host_local(state) && session->membership_version != NONE && session->member_count > 1)
	{
		network_observer_close_channel(session->observer, session->member_states[session->member_index].channel_index);
		network_session_enter_state_9(session);
	}
	else
	{
		network_session_close(session);
	}
}

// A reservation for a player already present starts out filled and uses no extra slot.
// @retail 0x62eb0
bool network_session_add_reservation(const dword *identity, c_network_game_session *session, const s_session_id *id, long timeout, long unknown18)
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
			memcpy(reservation->id, id, sizeof(reservation->id));
			reservation->unknown18 = unknown18;
			reservation->active = true;
			reservation->joined = network_session_find_player(session, (const dword *)reservation->identity) != NONE;
			reserved = true;
			goto done;
		}
	}
done:
	return reserved;
}

// If space runs out, the reservations already made for this group remain active.
// @retail 0x62e70
bool network_session_add_reservations(c_network_game_session *session, const dword *identities, const s_session_id *id, long count, long timeout, const long *values)
{
	bool result = true;

	for (long i = 0; i < count && result; i++)
		result = network_session_add_reservation(&identities[i * 3], session, id, timeout, values[i]);
	return result;
}

struct s_session_peer_map;
struct s_session_member_header;
bool session_peer_map_set_connected(s_session_peer_map *map, const s_session_member_header *member, bool connected);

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
			if (member_index != NONE && member_index != session->current_member)
			{
				network_session_set_countdown(session, message->start, message->countdown, message->mode, member_index, message->mode == 1 ? message->time : 0);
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
			network_session_disconnect(session, 1);
		result = true;
	}
	return result;
}

// Losing the host channel cancels a pending join. An established peer may start an election.
// @retail 0x5e5b0
bool network_session_handle_channel_closed(c_network_game_session *session, long remote_index)
{
	long channel_index = network_observer_find_channel(session->observer, session->owner_index, remote_index);
	long member_index = network_session_find_member_by_channel_inline(session, channel_index);

	if (session_state_is_live(session) && !session->is_session_host())
	{
		if (member_index == session->member_index)
			network_session_host_lost(session);
	}
	else if (session->state == 1 && member_index == session->member_index)
	{
		network_session_leave(session, false);
	}
	return true;
}

// During a host transition the proposal field holds the ready mask, including the new host's own bit.
// @retail 0x5e640
bool network_session_handle_peer_ready(c_network_game_session *session, long remote_index)
{
	bool result = false;

	if (session->state == 8)
	{
		long member_index = network_session_member_from_remote(session, remote_index);
		if (member_index != NONE && member_index != session->current_member && member_index != session->member_index)
		{
			*(dword *)&session->is_handoff_proposed |= 1 << member_index;
			session->member_states[member_index].needs_reestablishment = result;
			result = true;
		}
	}
	return result;
}

/* A host decline (type 0x13, 0x30 bytes) can include the identity of the current host. */
struct s_session_establish_refusal
{
	s_session_id session_id;
	bool has_reason;
	bool member_found;
	bool has_identity;
	byte unknown0b;
	s_session_member_identity identity;
};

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

	if (session->is_session_host() && member_index != NONE && member_index != session->current_member)
	{
		session->member_states[member_index].needs_reestablishment = result;
		result = true;
		goto done;
	}
	if (!session->is_session_host())
	{
		s_session_establish_refusal message;
		memset(&message, 0, sizeof(message));
		message.session_id = *(s_session_id *)&session->session_id_low;
		result = true;
		message.has_reason = result;
		message.member_found = member_index != NONE;
		if (session->state > 2 && session->state <= 8)
		{
			message.has_identity = result;
			message.identity = *(s_session_member_identity *)session->members[session->member_index].words;
		}
		network_observer_send_message(observer, owner, channel_index, false, _network_message_type_host_decline, sizeof(message), &message);
	}
done:
	return result;
}

struct s_network_message_player_refuse
{
	s_session_id session_id;
	long slot;
	dword identity[3];
};

// A refusal applies only while the local slot is empty. This handler returns false
// even when it records the refused identity.
// @retail 0x5f120
bool network_session_handle_player_refuse(c_network_game_session *session, const s_network_message_player_refuse *message, long remote_index)
{
	if (session_state_is_live(session) && network_session_channel_is_host(session, remote_index))
	{
		long slot = message->slot;
		if (slot >= 0 && slot < 4 && session->members[session->current_member].player_indices[slot] == NONE)
		{
			session->refused_players[slot * 13] = true;
			memcpy(&session->refused_players[message->slot * 13 + 1], message->identity, sizeof(message->identity));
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
			if (member_index != NONE && member_index != session->current_member)
			{
				long slot = message->slot;
				if (slot >= 0 && slot < 4)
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
		if (member_index == session->member_index)
			result = true;
		else if (session->current_member == session->member_index && member_index != NONE)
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
bool network_session_handle_peer_reestablish(c_network_game_session *session, const s_network_address_and_port *address)
{
	bool result = false;

	if (session->state == 9)
	{
		long member_index = network_session_find_member_by_address(session, address);
		if (member_index != NONE && member_index != session->current_member)
		{
			dword bit = 1 << member_index;
			dword *masks = (dword *)((byte *)&session->state_payload + 0xd0);
			if (masks[0] & bit)
				masks[0] &= ~bit;
			if (!(masks[1] & bit))
				masks[1] |= bit;
			if (session_peer_map_set_connected((s_session_peer_map *)&session->is_handoff_proposed, (const s_session_member_header *)session->members[member_index].words, false))
				session->host_search_time = network_session_time_now();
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
			if (member_index != NONE && member_index != session->current_member)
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
			if (member_index == session->leader_index && member_index != session->current_member && leader_index != NONE)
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
bool network_session_handle_host_handoff_acknowledge(c_network_game_session *session, long remote_index, const byte *message)
{
	bool result = false;

	if (session->state == 7 && session->is_handoff_proposed)
	{
		long member_index = network_session_member_from_remote(session, remote_index);
		if (member_index != NONE && member_index != session->current_member && member_index != session->member_index)
		{
			short index = *(short *)(message + 0x2c);
			if (index >= 0 && index < session->member_count && index == session->selected_host_index &&
				memcmp(message + 8, session->members[index].words, sizeof(s_session_member_identity)) == 0)
			{
				*(dword *)((byte *)&session->state_payload + 0x18) |= 1 << member_index;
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
			if (member_index == session->leader_index && member_index != session->current_member && boot_index != NONE && boot_index != member_index)
			{
				if (boot_index == session->current_member)
					network_session_disconnect(session, 1);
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
	if (session->state == 2)
	{
		const s_network_address_and_port *host_address;
		host_address = &((s_session_state_leaving_join_data *)&session->state_payload)->host_address;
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
		network_observer_send_message(session->observer, session->owner_index, session->member_states[member_index].channel_index, true, _network_message_type_leave_acknowledge, sizeof(message), &message);
		network_session_remove_member(session, member_index);
		if (session->listener)
			session->listener->member_left(&member_id);
		result = true;
	}
	else
	{
		long state = session->state;
		if (state == 7)
		{
			network_session_clear_peer(session, member_index);
		}
		else if (state == 8)
		{
			dword &mask = *(dword *)((byte *)&session->state_payload + 0x14);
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
		if (session->state > 2 && session->state <= 8 && member_index == session->member_index)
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
		else if (member_index == session->member_index)
			network_session_reset_7620(session);
		if (session->state == 8)
		{
			dword mask = ~(1 << member_index);
			*(dword *)&session->selected_host_index &= mask;
			*(dword *)&session->is_handoff_proposed &= mask;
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

struct s_session_summary;
bool session_summary_valid(const s_session_summary *summary);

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
	if (member_index != NONE && member_index != session->current_member)
	{
	bool changed = false;
	result = true;
	if (member_index == session->leader_index)
	{
		if (message->change_mode && session->type != message->mode)
			network_session_set_mode(session, message->mode);
		// A nonzero language value triggers the change even if change_language is clear.
		if (message->language && session->language != message->language)
		{
			session->language = message->language;
			changed = true;
		}
		if (message->change_value498c && session->privacy != message->privacy)
		{
			session->privacy = message->privacy;
			changed = true;
		}
		if (message->change_value49a4 && session->lobby_mode != message->lobby_type)
		{
			session->lobby_mode = message->lobby_type;
			changed = true;
		}
		if (message->change_value49c4 && session->is_end_requested != message->game_end_requested)
		{
			session->is_end_requested = message->game_end_requested;
			changed = true;
		}
		if (message->change_value49c8 && session->matchmaking_list_index != message->matchmaking_list_index)
		{
			session->matchmaking_list_index = message->matchmaking_list_index;
			changed = true;
		}
		if (message->change_value49f8 && session->lobby_status_code != message->lobby_status)
		{
			session->lobby_status_code = message->lobby_status;
			changed = true;
		}
		if (message->change_summary)
		{
			bool valid = message->summary_valid;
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
		if (message->change_value4d08)
		{
			if (session->campaign_id != message->campaign_id || session->map_id != message->map_id || strncmp(session->string4d10, message->string4d10, sizeof(session->string4d10)) != 0)
			{
				session->campaign_id = message->campaign_id;
				session->map_id = message->map_id;
				string_copy_bounded(session->string4d10, message->string4d10, sizeof(session->string4d10));
				changed = true;
			}
		}
		if (message->change_value4dac && session->simulation_kind != message->session_kind)
		{
			session->simulation_kind = message->session_kind;
			changed = true;
		}
		if (message->change_data4db0 && memcmp(session->multiplayer_rules, message->multiplayer_rules, sizeof(session->multiplayer_rules)) != 0)
		{
			memcpy(session->multiplayer_rules, message->multiplayer_rules, sizeof(session->multiplayer_rules));
			changed = true;
		}
		if (message->change_name && wcsncmp(session->replicated_name, message->name, 32) != 0)
		{
			wchar_t *name = session->replicated_name;
			wcsncpy(name, message->name, 31);
			name[31] = 0;
			changed = true;
		}
		if (message->change_value49a1 && memcmp(session->leader_is_editing, &message->leader_is_editing, sizeof(message->leader_is_editing)) != 0)
		{
			session->leader_is_editing[0] = message->leader_is_editing;
			changed = true;
		}
		if (message->change_value5dd0 && session->selected_difficulty != message->challenge_level)
		{
			session->selected_difficulty = message->challenge_level;
			changed = true;
		}
		if (message->change_data5ddc)
		{
			bool valid = message->data5ddc_valid;
			if (valid != session->has_join_destination || memcmp(session->join_destination, message->destination, sizeof(session->join_destination)) != 0)
			{
				if (!valid)
				{
					session->has_join_destination = valid;
					memset(session->join_destination, 0, sizeof(session->join_destination));
					changed = true;
				}
				else if (network_session_id_differs(session, (const s_parameters_part *)message->destination))
				{
					session->has_join_destination = true;
					memcpy(session->join_destination, message->destination, sizeof(session->join_destination));
					changed = true;
				}
				else
				{
					result = false;
				}
			}
		}
	}
	if (message->change_flag49fc && session->is_matchmaking_stop_requested != message->matchmaking_stop_requested)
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

/* The host's proposal and each peer's reply use the same 0x2e-byte handoff message. */
#pragma pack(push, 2)
struct s_network_message_handoff
{
	s_session_id session_id;
	s_session_member_identity identity;
	short member_index;
};
#pragma pack(pop)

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
				member_index != session->member_index)
			{
				if (member_index != session->current_member || !network_session_has_begun_leaving(session))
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
		if (member_index != NONE && member_index != session->current_member)
		{
			long slot = message->slot;
			if (slot >= 0 && slot < 4)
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

/* The host checks the machine identity and the places needed by all players in the request. */
struct s_session_join_request
{
	long player_count;
	dword identities[0x52];
	bool ignore_reservations;
	byte unknown14d[0x188 - 0x14d];
	s_session_member_identity identity;
};

bool network_session_is_full(c_network_game_session *session, long peer_count, long player_count);
bool network_session_players_fit(c_network_game_session *session, long count, const dword *identities, bool ignore_reservations);

// Zero lets the request proceed. Refusal codes are 2 for privacy, 3 for an unavailable host
// and 4 for lack of space. A known member skips the capacity checks.
// @retail 0x62fe0
long network_session_evaluate_join_request(c_network_game_session *session, const s_session_join_request *request)
{
 long result = 0;
 if (!session->is_session_host())
  result = 3;
 else if (session->privacy > 1)
  result = 2;
 else
 {
  long state = session->state;
  if (state == 7 || state == 6 || state == 8)
   result = 3;
  else if (network_session_find_member(session, &request->identity) == NONE)
  {
   long player_count = request->player_count;
   if (network_session_is_full(session, 1, player_count) || !network_session_players_fit(session, player_count, request->identities, request->ignore_reservations))
    result = 4;
  }
 }
 return result;
}

/* In state 8 the new host tracks which peers it has notified and which are ready or leaving. */
struct s_session_transition_state
{
	long transition_flags;
	long host_index;
	long time;
	dword sent_mask;
	dword ready_peer_mask;
	dword leaving_peer_mask;
};

static __forceinline bool session_transition_member_is_notified(s_session_transition_state *state, long index)
{
	dword notified_members = state->sent_mask;
	dword member_bit = 1 << index;
	return (bool)(notified_members & member_bit);
}

// The new host delays notifying the former host until all other members are ready or leaving.
// A timeout lets it send the notice even if some members have yet to answer.
// @retail 0x62550
void network_session_send_host_reestablish(c_network_game_session *session)
{
	s_session_transition_state *transition = (s_session_transition_state *)&session->state_payload;
	bool timed_out = false;
	dword done = (1 << transition->host_index) | transition->leaving_peer_mask | transition->ready_peer_mask;
	if (done == (1 << session->member_count) - 1)
		timed_out = true;
	else
	{
		long start = transition->time;
		if (network_session_time_now() - start >= g_network_configuration.former_host_notification_time)
			timed_out = true;
	}
	for (long i = 0; i < session->member_count; i++)
	{
		if (i == transition->host_index && !timed_out)
			continue;
		dword bit = 1 << i;
		if (!session_transition_member_is_notified(transition, i) && session->member_states[i].has_channel)
		{
			long channel_index = session->member_states[i].channel_index;
			s_network_observer *observer = session->observer;
			if (observer->channels[channel_index].state == 7)
			{
				s_session_id id = *(s_session_id *)&session->session_id_low;
				network_observer_send_message(observer, session->owner_index, channel_index, false, _network_message_type_host_reestablish, sizeof(id), &id);
				transition->sent_mask |= bit;
			}
		}
	}
}

// The new host counts itself as ready and asks peers to confirm the change.
// The flag requests another host search after the transition settles.
// @retail 0x61570
void __stdcall network_session_become_host(c_network_game_session *session, bool flag)
{
	if (session->member_count > 1)
	{
		bool hosting = session->is_session_host();
		long previous_host = session->member_index;
		if (!hosting)
		{
			network_session_reset_membership(session, true);
			session->member_index = session->current_member;
		}
		s_session_transition_state transition;
		memset(&transition, 0, sizeof(transition));
		((byte *)&transition.transition_flags)[0] = 0;
		transition.time = network_session_time_now();
		transition.host_index = previous_host;
		((byte *)&transition.transition_flags)[1] = flag;
		transition.sent_mask = 1 << session->current_member;
		transition.ready_peer_mask = transition.sent_mask;
		network_session_enter_state_with_data(session, 8, &transition, sizeof(transition));
		for (long i = 0; i < session->member_count; i++)
		{
			s_network_session_member_state *member = &session->member_states[i];
			if (member->has_channel && session->observer->channels[member->channel_index].state == 1)
				network_observer_request_channel(session->observer, member->channel_index);
		}
		network_session_send_host_reestablish(session);
	}
	else
		network_session_enter_state_5(session);
}

bool transport_title_address_update(void);
void transport_get_random_bytes(long count, byte *buffer);
void network_session_enter_state_5(c_network_game_session *session);
extern "C" DWORD WINAPI XGetLanguage(void);

// A new session starts with this machine as both host and leader and a clock set to zero.
// The reservation timeout is in milliseconds. NONE holds places indefinitely and zero skips reservations.
// @retail 0x59bd0
bool __stdcall network_session_host(c_network_game_session *session, long mode, long local, const XNKID *kid, const XNKEY *key, long count, const dword *identities, const long *values, const s_session_id *id, long timeout)
{
	bool result = true;
	s_session_member_identity identity;
	if (!mode)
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
			if (!network_session_join_key(session, mode, kid, key, local))
				result = false;
		}
		else if (!network_session_create_key(session, local, mode))
			result = false;
	}
	if (result)
	{
		session->network_type = mode;
		memset(&session->update_count, 0, 0x14b0);
		session->type = 1;
		session->mode_change_count = 0;
		session->mode_start_time = network_session_time_now();
		session->update_count = 0;
		session->language = get_current_language();
		session->privacy = 0;
		session->max_member_count = 16;
		session->max_player_count = 16;
		session->lobby_mode = 0;
		session->matchmaking_list_index = NONE;
		session->campaign_id = NONE;
		session->map_id = NONE;
		transport_get_random_bytes(8, (byte *)&session->game_id_low);
		session->selected_difficulty = NONE;
		session->delay_start_time = NONE;
		session->voice_relay_index = NONE;
		session->initial_random_state = 0xdeadbeef;
		session->simulation_kind = 1;
		session->is_countdown_active = false;
		session->countdown_time = 0;
		session->countdown_mode = 0;
		memset(&session->membership_version, 0, 0x2494);
		session->has_membership_error = false;
		session->member_index = 0;
		session->current_member = 0;
		network_session_add_member(session, session->member_count, &identity, false, NONE, id);
		session->membership_change_count++;
		session->leader_index = 0;
		session->membership_version = 0;
		memset(&session->baseline_membership_version, 0, 0x2494);
		session->baseline_membership_version = NONE;
		memset(&session->baseline_parameters_version, 0, 0x14b0);
		session->baseline_parameters_version = NONE;
		long clock = -network_session_time_now();
		session->has_clock_offset = true;
		session->clock_offset_ticks = clock;
		session->creation_time = time(NULL);
		network_session_enter_state_5(session);
		if (timeout == NONE || timeout > 0)
			network_session_add_reservations(session, identities, id, count, timeout, values);
	}
	return result;
}

/* Each observer owner records which session handles events on its channels. */
struct s_network_observer_owner_view
{
 byte field_0[0x14];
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
bool network_session_initialize(c_network_game_session *session, long owner_index, s_network_observer *observer, c_network_game_session **sessions, long value14, long value38, void *unknown04)
{
	session->session_kind = value14;
	session->key_index = value38;
	session->out_of_band_sender = unknown04;
	session->observer = observer;
	*(c_network_game_session ***)session->session_list = sessions;
	session->owner_index = owner_index;
	sessions[owner_index] = session;
	s_network_observer_owner_view *owner = (s_network_observer_owner_view *)((byte *)observer + sizeof(s_network_observer_owner) * session->owner_index);
	network_observer_owner_initialize(owner, session);
	session->network_type = NONE;
	session->member_index = NONE;
	session->has_membership_error = false;
	memset(&session->membership_version, 0, 0x2494);
	memset(&session->baseline_membership_version, 0, 0x2494);
	session->baseline_membership_version = NONE;
	session->membership_version = NONE;
	memset(&session->update_count, 0, 0x14b0);
	memset(&session->baseline_parameters_version, 0, 0x14b0);
	session->update_count = NONE;
	session->baseline_parameters_version = NONE;
	session->state = 0;
	session->current_member = NONE;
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

long network_observer_channel_connect_status(s_network_observer *observer, long channel_index);

struct s_session_join_message
{
	word version;
	word unknown02;
	s_session_id session_id;
	s_session_remote remote;
};

// The peer sends the join request out of band once the host channel connects.
// Retries use the same request and nonce.
// @retail 0x62300
void network_session_send_join_request(c_network_game_session *session)
{
	s_session_state_joining_data *data = session_state_joining(session);
	if (network_observer_channel_connect_status(session->observer, data->host_channel_index) == 2)
	{
		if (network_session_time_since(data->request_time) > g_network_configuration.join_request_retry_time)
		{
			s_session_join_message message;
			memset(&message, 0, sizeof(message));
			message.version = 2;
			message.session_id = *(s_session_id *)&session->session_id_low;
			message.remote = data->remote;
			network_message_of_band_queue(session->out_of_band_sender, (long)&data->host_address,
				_network_message_type_join_request, sizeof(message), &message);
			data->request_count++;
			data->request_time = network_session_time_now();
		}
	}
}

// The connection and the wait for the first roster and settings have separate time limits.
// Once both updates arrive, the peer enters state 3 and signals the leader if it has a channel.
// @retail 0x617c0
void network_session_update_joining(c_network_game_session *session)
{
	s_session_state_joining_data *data = session_state_joining(session);
	if (network_observer_channel_connect_status(session->observer, data->host_channel_index) != 2)
	{
		if (network_session_time_since(data->time) > g_network_configuration.join_channel_wait_time)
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
	if (session->state == 1)
		network_session_send_join_request(session);
}

void transport_get_random_identifier(byte *buffer);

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
	const s_session_member_identity *host, const s_session_remote *remote, const s_network_address_and_port *address)
{
	s_session_state_joining_data data;
	memset(&data, 0, sizeof(data));
	data.host_channel_index = channel_index;
	data.host_identity = *host;
	data.host_address = *address;
	data.time = network_session_time_now();
	data.channel_connected_time = 0;
	data.remote = *remote;
	join_request_generate_nonce(&data.remote.unknown14d[0x180 - 0x14d]);
	session->user_reset_count++;
	memset(session->refused_players, 0, sizeof(session->refused_players));
	session->member_index = 0;
	session->last_sync_reply_time = NONE;
	session->last_sync_request_time = NONE;
	network_session_add_member(session, 0, host, true, channel_index, 0);
	network_session_add_member(session, 1, (const s_session_member_identity *)remote->member_identity, false, NONE, 0);
	session->current_member = 1;
	network_session_enter_state_with_data(session, 1, &data, sizeof(data));
	network_session_send_join_request(session);
}

long network_observer_attach_channel(s_network_observer *observer, long owner_index, const XNADDR *address);

// The host refuses a retry if the existing member lacks a channel (reason 5). It reuses the entry
// only for an exact identity match while waiting for properties within the grace period. Otherwise
// it replaces the entry. Failure to attach a channel gives reason 7.
// @retail 0x5c720
bool __stdcall network_session_admit_machine(c_network_game_session *session, const s_session_member_identity *identity,
	long player_count, const dword *identities, const long *values, bool reserve,
	long timeout, const s_session_id *id, long *reason)
{
	bool result = true;
	s_session_machine_address machine = *(const s_session_machine_address *)((const byte *)identity + 0xa);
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
			*reason = 7;
			goto done;
		}
	}
	else
	{
		s_network_session_member_state *state = &session->member_states[member];
		if (!state->has_channel)
		{
			result = false;
			*reason = 5;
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
			*reason = 7;
			goto done;
		}
	}
	if (reserve)
	{
		for (long i = 0; i < player_count; i++)
		{
			s_reservation *reservation;
			if (network_session_find_reservation((s_reservation_session *)session, identities + i * 3, &reservation))
			{
				// The repeated reservation lookup matches the original's code.
				reservation = 0;
				if (network_session_find_reservation((s_reservation_session *)session, identities + i * 3, &reservation))
					*(bool *)reservation = false;
			}
			network_session_add_reservation(identities + i * 3, session, id, timeout, values[i]);
		}
	}
	network_session_add_member(session, session->member_count, identity, true, channel, id);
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
 if (!reason && network_session_admit_machine(session, &request->identity, request->player_count,
  request->identities, (const long *)((const byte *)request + 0xc4),
  request->ignore_reservations, *(const long *)((const byte *)request + 0x150),
  (const s_session_id *)((const byte *)request + 0x144), &reason))
  result = true;
 else
 {
  long message[3];
  memset(message, 0, sizeof(message));
  message[0] = session->session_id_low;
  message[1] = session->session_id_high;
  message[2] = reason;
  network_message_of_band_queue(session->out_of_band_sender, address, 10, sizeof(message), message);
 }
 return result;
}

bool network_observer_channel_timed_out(s_network_observer *observer, long owner, long channel_index);

/* The separate calls and the copy of the owner index match the original's code. */
#pragma inline_depth(0)
// A peer confirms the new host and resumes normal updates. The former host announces the
// successor to the other members before following through on a pending departure.
// @retail 0x5e3f0
bool __stdcall network_session_handle_host_reestablish(c_network_game_session *session, const s_network_address_and_port *address)
{
 long member = network_session_find_member_by_address(session, address);
 bool was_host = false;
 bool leave = false;
 if (member != NONE && member != session->current_member)
 {
  long state = session->state;
  bool take = false;
  if (state == 9)
   take = true;
  else if (state > 2 && state <= 8)
  {
   long host = session->member_index;
   if (member != host)
   {
    if (member == session->pending_host_index)
     take = true;
    else if (!session->is_session_host())
    {
     s_network_session_member_state *host_state = &session->member_states[host];
     __assume(host_state != NULL);
     long owner = session->owner_index;
     if (!network_observer_channel_timed_out(session->observer, owner, host_state->channel_index))
      take = true;
    }
   }
  }
  if (take)
  {
   if (session->is_session_host())
   {
    struct s_handoff_announcement
    {
     s_session_id id;
     byte flags[4];
     s_session_member_identity identity;
    } message;
    memset(&message, 0, sizeof(message));
    message.id = *(s_session_id *)&session->session_id_low;
    message.flags[0] = 1;
    message.flags[1] = 1;
    message.flags[2] = 1;
    memcpy(&message.identity, session->members[member].words, sizeof(message.identity));
    network_session_send_to_members(session, 0, 0x13, sizeof(message), &message);
    was_host = true;
    if (session->state == 7 && *(byte *)&session->state_payload)
     leave = true;
   }
   session->member_index = member;
   session->pending_host_index = NONE;
   if (was_host)
    network_session_reset_membership(session, false);
   if (session->state != 4)
    network_session_enter_state_established(session);
  }
 }
 if (network_session_address_is_peer(session, address))
 {
  s_session_id id = *(s_session_id *)&session->session_id_low;
  s_network_session_member_state *member_state = &session->member_states[session->member_index];
  if (member_state->has_channel)
   network_observer_send_message(session->observer, session->owner_index, member_state->channel_index,
    false, 0x14, sizeof(id), &id);
  if (leave)
   session->leave(false);
  return true;
 }
 return false;
}
#pragma inline_depth()

struct s_network_session_list;
c_network_game_session *network_session_manager_find_session(s_network_session_list *manager, const s_session_id *id);
bool transport_security_find_address(long key_index, long local, word port, const XNADDR *xnaddr, s_network_address_and_port *address);

__forceinline long network_session_time_now(void);

// A join closes any previous copy of the same session and opens a channel to the remote host.
// Success means the join has started. The peer still needs the host's first updates.
// @retail 0x59e50
bool __stdcall network_session_join(c_network_game_session *session, long mode, long local,
 const XNKID *kid, const XNKEY *key, const s_session_member_identity *host,
 long count, const dword *identities, const long *values, const long *other_values,
 bool reserve, long timeout, const s_session_id *id, const void *extra)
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
   if (transport_security_find_address(session->key_index, local, 0x3e9, (const XNADDR *)host, &address))
   {
    bool loopback = false;
    if (address.address_length == 4)
     loopback = address.ipv4_address == 0x7f000001;
    if (!loopback)
    {
     long owner = session->owner_index;
     s_network_observer *observer = session->observer;
     long channel = network_observer_attach_channel(observer, owner, (const XNADDR *)host);
     if (channel == NONE)
      result = false;
     else
     {
      session->network_type = mode;
      memset(&session->update_count, 0, 0x14b0);
      session->update_count = NONE;
      session->has_membership_error = false;
      memset(&session->membership_version, 0, 0x2494);
      session->membership_version = NONE;
      session->member_index = NONE;
      memset(session->member_states, 0, sizeof(session->member_states));
      session->current_member = NONE;
      session->clock_offset_ticks = -network_session_time_now();
      session->has_clock_offset = true;
      s_session_remote remote;
      memset(&remote, 0, sizeof(remote));
      remote.id = count;
      memcpy(remote.player_identities, identities, count * 12);
      memcpy((byte *)&remote + 0xc4, values, count * 4);
      memcpy((byte *)&remote + 0x104, other_values, count * 4);
      remote.has_address = reserve;
      if (reserve)
       *(long *)((byte *)&remote + 0x150) = timeout;
      memcpy(remote.party_session_id, id, sizeof(*id));
      memcpy(remote.member_identity, &identity, sizeof(identity));
      if (extra)
       memcpy((byte *)&remote + 0x154, extra, 0x2c);
      network_session_enter_state_joining(session, channel, host, &remote, &address);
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

struct s_network_message_session_query;

// The listener can queue a request that passes the host's checks. Without a listener,
// the host replies immediately. A failed check always gets an immediate refusal.
// @retail 0x63080
bool __stdcall network_session_handle_join_request(c_network_game_session *session, const s_network_message_session_query *message,
 const s_network_address_and_port *address)
{
 s_session_join_request request;
 memcpy(&request, (const byte *)message + 0xc, sizeof(request));
 long reason = network_session_evaluate_join_request(session, &request);
 if (!reason && session->listener)
  session->listener->join_requested(address, &request);
 else
  network_session_reply_join_request(session, (long)address, &request, reason);
 return true;
}

inline long count_bits(dword value);

bool network_session_member_is_better_host(const s_session_member *members, long first_index, long second_index, long player_count);

struct s_session_host_choice
{
 bool leave;
 byte unknown01[3];
 dword candidates;
 long search_time;
 long selected;
 bool proposed;
 byte unknown11[3];
 long proposal_time;
 dword acknowledged;
 bool committed;
 byte unknown1d[3];
 long commit_time;
};

#pragma pack(push, 1)
struct s_session_host_proposal
{
 s_session_id id;
 s_session_member_identity member;
 short index;
};
#pragma pack(pop)

// The host considers only peers to which it has sent the latest roster and settings. If it plans
// to stay, a successor must also reach every member and rank higher than the current host.
// If the search expires, the host stays in charge or disbands if it needs to leave.
// @retail 0x61ac0
void __stdcall network_session_update_host_handoff(c_network_game_session *session)
{
 s_session_host_choice *choice = (s_session_host_choice *)&session->state_payload;
 bool complete = false;
 if (choice->selected == NONE)
 {
  if (choice->candidates)
  {
   long selected = choice->leave ? NONE : session->current_member;
   dword eligible = 0;
   for (long i = 0; i < session->member_count; i++)
   {
    if ((choice->candidates & (1 << i)) &&
     session->member_states[i].last_membership_version == session->membership_version &&
     session->member_states[i].last_parameters_version == *(long *)((byte *)session + 0x4978) &&
     (choice->leave || *(dword *)((byte *)&session->members[i] + 0x9c) == (1u << session->member_count) - 1))
    {
     eligible |= 1 << i;
     if (selected == NONE || network_session_member_is_better_host(session->members, i, selected, session->member_count))
      selected = i;
    }
   }
   if (selected == session->current_member)
   {
    if (eligible == choice->candidates)
     complete = true;
   }
   else if (selected != NONE)
   {
    choice->selected = selected;
    choice->candidates &= ~(1 << selected);
   }
  }
  else
   complete = true;
 }
 if (choice->selected != NONE)
 {
  if (!choice->proposed)
  {
   s_session_host_proposal message;
   memset(&message, 0, sizeof(message));
   message.id = *(s_session_id *)&session->session_id_low;
   message.index = (short)choice->selected;
   message.member = *(s_session_member_identity *)&session->members[choice->selected];
   network_session_send_to_members(session, 0, 15, sizeof(message), &message);
   choice->proposed = true;
   choice->proposal_time = network_session_time_now();
   choice->acknowledged = 1 << session->current_member;
  }
  if (choice->proposed && !choice->committed)
  {
   long proposal_start = choice->proposal_time;
   long elapsed = network_session_time_now() - proposal_start;
   bool commit = false;
   if (choice->acknowledged == (1u << session->member_count) - 1)
    commit = true;
   // After the wait, the successor's own acknowledgement is enough to commit the handoff.
   else if (elapsed >= g_network_configuration.host_proposal_wait_time)
   {
    if (choice->acknowledged & (1 << choice->selected))
     commit = true;
    else
     network_session_clear_peer(session, choice->selected);
   }
   if (commit)
   {
    s_session_id id = *(s_session_id *)&session->session_id_low;
    s_network_session_member_state *member = &session->member_states[choice->selected];
    if (member->has_channel)
     network_observer_send_message(session->observer, session->owner_index, member->channel_index, false, 17, sizeof(id), &id);
    choice->committed = true;
    choice->commit_time = network_session_time_now();
    session->pending_host_index = choice->selected;
   }
  }
  if (choice->committed)
  {
   long commit_time = choice->commit_time;
   if (network_session_time_now() - commit_time >= g_network_configuration.host_commit_wait_time)
    network_session_clear_peer(session, choice->selected);
  }
 }
 else
 {
  long search_start = choice->search_time;
  if (network_session_time_now() - search_start >= g_network_configuration.successor_search_time)
   complete = true;
 }
 if (complete)
 {
  bool leave = choice->leave;
  network_session_enter_state_5(session);
  if (leave)
   session->leave(true);
 }
}

struct s_session_peer_transition
{
 long start_time;
 long send_time;
 long selection_time;
 long selected;
 byte map[0xc0];
 dword pending;
 dword failed;
 long times[16];
};
long network_session_build_peer_map(c_network_game_session *session, s_session_peer_map *map);
long session_peer_map_find_machine(s_session_peer_map *map, const s_session_member_header *member);

// Each peer circulates its choice of host. This machine can take over when every remaining
// peer agrees. If any peers drop out, the choice must also stay stable for a time.
// @retail 0x61ef0
void __stdcall network_session_update_election(c_network_game_session *session)
{
 long one = 1;
 bool flag = true;
 s_session_peer_transition *transition = (s_session_peer_transition *)&session->state_payload;
 for (long i = 0; i < session->member_count; i++)
 {
  if (i != session->current_member)
  {
   /* The repeated read of the pending mask matches the original's code. */
   dword pending = *(volatile dword *)&transition->pending;
   dword bit = one << i;
   if (pending & bit)
   {
    if (network_session_time_since(transition->times[i]) >= g_network_configuration.election_peer_wait_time)
    {
     transition->pending &= ~bit;
     transition->failed |= bit;
    }
    if (transition->pending & bit)
     continue;
   }
   if (!(transition->failed & bit) && network_session_time_since(transition->start_time) >= g_network_configuration.election_peer_wait_time)
    transition->failed |= bit;
  }
 }
 if (transition->selected == session->current_member)
 {
  long failed = 0;
  long missing = 0;
  s_session_peer_map *map = (s_session_peer_map *)transition->map;
  for (long i = 0; i < session->member_count; i++)
  {
   if (transition->failed & (one << i))
    failed++;
   else
   {
    long index = session_peer_map_find_machine(map, (const s_session_member_header *)&session->members[i]);
    bool present = false;
    if (index != NONE) present = (*(dword *)((byte *)map + 0xbc) & (one << index)) != 0;
    if (!present) missing++;
   }
  }
  if ((failed <= 0 || (network_session_time_since(transition->start_time) >= g_network_configuration.election_peer_wait_time &&
    network_session_time_since(transition->selection_time) >= g_network_configuration.election_stability_time)) && !missing)
   network_session_become_host(session, flag);
 }
 else if (transition->failed & (one << transition->selected))
 {
  transition->selected = network_session_build_peer_map(session, (s_session_peer_map *)transition->map);
  transition->selection_time = network_session_time_now();
 }
 if (session->state == 9)
 {
  // A change of candidate or connectivity allows an early resend after 500 milliseconds.
  if (!transition->send_time || network_session_time_since(transition->send_time) >= g_network_configuration.election_resend_time ||
   (transition->selection_time - transition->send_time > 0 && network_session_time_since(transition->send_time) >= 500))
  {
   struct { s_session_id id; byte map[0xc0]; } message;
   memset(&message, 0, sizeof(message));
   message.id = *(s_session_id *)&session->session_id_low;
   memcpy(message.map, transition->map, sizeof(message.map));
   for (long i = 0; i < session->member_count; i++)
   {
    s_network_session_member_state *member = &session->member_states[i];
    if (member->has_channel)
     network_observer_send_message(session->observer, session->owner_index, member->channel_index, flag, 22, sizeof(message), &message);
   }
   transition->send_time = network_session_time_now();
  }
  if (network_session_time_since(transition->start_time) >= g_network_configuration.host_election_time)
   network_session_close(session);
 }
}

struct s_session_property_value;
void session_property_value_set_kind1(s_session_property_value *value, long a, long b, long c, long d);
void session_property_value_set_kind2(s_session_property_value *value, long value14);
void session_property_value_set_kind3(s_session_property_value *value, long value18);
void session_property_value_set_kind4(s_session_property_value *value);

// The peer applies changes to a copy of its settings. A mismatched base version, invalid roster
// summary or destination pointing back to this session makes the update fail.
// @retail 0x5d5a0
bool __stdcall network_session_merge_parameters_update(c_network_game_session *session, const byte *update, byte *output)
{
 bool result = false;
 memcpy(output, &session->update_count, 0x14b0);
 if (*(const long *)(update + 0xc) != NONE && *(const long *)(update + 0xc) != session->update_count)
  goto done;
 *(long *)output = *(const long *)(update + 8);
 bool valid = true;
 // The receiving machine times a new mode from the moment it applies the change.
 if (update[0x10])
 {
  *(long *)(output + 8) = *(const long *)(update + 0x14);
  *(long *)(output + 4) = *(const long *)(update + 0x18);
  *(long *)(output + 0xc) = network_session_time_now();
 }
 if (update[0x1c]) memcpy(output + 0x10, update + 0x20, 4);
 if (update[0x24]) memcpy(output + 0x14, update + 0x28, 4);
 if (update[0x2c]) memcpy(output + 0x18, update + 0x30, 8);
 if (update[0x38])
 {
  output[0x20] = update[0x39];
  if (update[0x39]) memcpy(output + 0x21, update + 0x3a, 8);
 }
 if (update[0x42]) memcpy(output + 0x2c, update + 0x44, 4);
 if (update[0x48]) memcpy(output + 0x4c, update + 0x49, 1);
 if (update[0x4a]) memcpy(output + 0x50, update + 0x4c, 4);
 if (update[0x50]) memcpy(output + 0x84, update + 0x51, 1);
 if (update[0x70]) memcpy(output + 0x80, update + 0x74, 4);
 if (update[0x52])
 {
  switch (*(const long *)(update + 0x54))
  {
  case 1: session_property_value_set_kind1((s_session_property_value *)(output + 0x54), *(const long *)(update + 0x58), *(const long *)(update + 0x5c), *(const long *)(update + 0x60), *(const long *)(update + 0x64)); break;
  case 2: session_property_value_set_kind2((s_session_property_value *)(output + 0x54), *(const long *)(update + 0x68)); break;
  case 3: session_property_value_set_kind3((s_session_property_value *)(output + 0x54), *(const long *)(update + 0x6c)); break;
  case 4: session_property_value_set_kind4((s_session_property_value *)(output + 0x54)); break;
  default: *(long *)(output + 0x54) = 0; *(long *)(output + 0x58) = 0; *(long *)(output + 0x5c) = 0; *(long *)(output + 0x60) = 0; *(long *)(output + 0x64) = 0; *(long *)(output + 0x68) = 0; *(long *)(output + 0x6c) = 0; break;
  }
 }
 if (update[0x88])
 {
  if (!update[0x89])
  {
   output[0x85] = false;
   memset(output + 0x88, 0, 0x308);
  }
  else if (session_summary_valid((const s_session_summary *)(update + 0x8c)))
  {
   output[0x85] = true;
   memcpy(output + 0x88, update + 0x8c, 0x308);
  }
  else valid = false;
 }
 if (update[0x78])
 {
  byte flag = update[0x79];
  output[0x70] = flag;
  if (!flag) memset(output + 0x78, 0, 8);
  else memcpy(output + 0x78, update + 0x80, 8);
 }
 if (update[0x394])
 {
  *(long *)(output + 0x390) = *(const long *)(update + 0x398);
  *(long *)(output + 0x394) = *(const long *)(update + 0x39c);
  char *name = (char *)output + 0x398;
  strncpy(name, (const char *)update + 0x3a0, 0x80);
  name[0x7f] = 0;
 }
 if (update[0x420]) memcpy(output + 0x428, update + 0x428, 0x8);
 if (update[0x430]) memcpy(output + 0x430, update + 0x434, 0x4);
 if (update[0x438]) memcpy(output + 0x434, update + 0x43c, 0x4);
 if (update[0x440]) memcpy(output + 0x438, update + 0x444, 0x130);
 if (update[0x574])
 {
  wchar_t *name = (wchar_t *)(output + 0x568);
  wcsncpy(name, (const wchar_t *)(update + 0x576), 31);
  name[31] = 0;
 }
 if (update[0x5b6])
 {
  output[0x5a8] = update[0x5b7];
  memcpy(output + 0x5ac, update + 0x5b8, 0x6c);
  memcpy(output + 0x618, update + 0x624, 0xe40);
 }
 if (update[0x1464]) output[0x29] = update[0x1465];
 if (update[0x1466]) *(word *)(output + 0x1458) = *(const word *)(update + 0x1468);
 // Both delay modes carry a start time. Only mode 1 identifies the player who caused the delay.
 if (update[0x146a])
 {
  output[0x30] = update[0x146b];
  *(long *)(output + 0x34) = *(const long *)(update + 0x146c);
  long mode = *(const long *)(update + 0x1470);
  *(long *)(output + 0x38) = mode;
  if (mode == 1)
  {
   *(long *)(output + 0x3c) = *(const long *)(update + 0x1474);
   memcpy(output + 0x40, update + 0x1478, 12);
  }
  else
  {
   if (mode == 2) *(long *)(output + 0x3c) = *(const long *)(update + 0x1474);
   else *(long *)(output + 0x3c) = NONE;
   memset(output + 0x40, 0, 12);
  }
 }
 if (update[0x1484])
 {
  if (!update[0x1485])
  {
   output[0x1460] = false;
   memset(output + 0x1464, 0, 0x44);
  }
  else
  {
   const byte *data = update + 0x1488;
   if (network_session_id_differs(session, (const s_parameters_part *)data))
   {
   output[0x1460] = true;
   memcpy(output + 0x1464, data, 0x44);
   }
   else valid = false;
  }
 }
 if (update[0x14cc]) *(long *)(output + 0x14a8) = *(const long *)(update + 0x14d0);
 result = valid;
done:
 return result;
}

// The host sends only groups that differ from the previous settings. With no previous copy,
// the base version is NONE and the update includes every group.
// @retail 0x609e0
void __stdcall network_session_build_parameters_update(c_network_game_session *session, const byte *current, const byte *previous, byte *update)
{
 memset(update, 0, 0x14d8);
 memcpy(update, &session->session_id_low, 8);
 *(long *)(update + 8) = *(const long *)current;
 long base_version;
 if (!previous)
  base_version = NONE;
 else
  base_version = *(const long *)previous;
 *(long *)(update + 0xc) = base_version;
 if (!previous || (*(const long *)(current + 4) != *(const long *)(previous + 4) || *(const long *)(current + 0x8) != *(const long *)(previous + 0x8)))
 {
  update[0x10] = true;
  memcpy(update + 0x14, current + 8, 4);
  memcpy(update + 0x18, current + 4, 4);
  update[0x11] = *((byte *)session + 0x765c);
 }
 if (!previous || memcmp(current + 0x10, previous + 0x10, 0x4))
 {
  update[0x1c] = true;
  memcpy(update + 0x20, current + 0x10, 0x4);
 }
 if (!previous || memcmp(current + 0x14, previous + 0x14, 0x4))
 {
  update[0x24] = true;
  memcpy(update + 0x28, current + 0x14, 0x4);
 }
 if (!previous || (*(const long *)(current + 0x18) != *(const long *)(previous + 0x18) || *(const long *)(current + 0x1c) != *(const long *)(previous + 0x1c)))
 {
  update[0x2c] = true;
  memcpy(update + 0x30, current + 0x18, 0x8);
 }
 if (!previous || current[0x20] != previous[0x20] || memcmp(current + 0x21, previous + 0x21, 8))
 {
  update[0x38] = true;
  byte listing_present = current[0x20];
  update[0x39] = listing_present;
  if (listing_present) memcpy(update + 0x3a, current + 0x21, 8);
 }
 if (!previous || memcmp(current + 0x2c, previous + 0x2c, 0x4))
 {
  update[0x42] = true;
  memcpy(update + 0x44, current + 0x2c, 0x4);
 }
 if (!previous || memcmp(current + 0x4c, previous + 0x4c, 0x1))
 {
  update[0x48] = true;
  memcpy(update + 0x49, current + 0x4c, 0x1);
 }
 if (!previous || memcmp(current + 0x50, previous + 0x50, 0x4))
 {
  update[0x4a] = true;
  memcpy(update + 0x4c, current + 0x50, 0x4);
 }
 if (!previous || memcmp(current + 0x84, previous + 0x84, 0x1))
 {
  update[0x50] = true;
  memcpy(update + 0x51, current + 0x84, 0x1);
 }
 if (!previous || memcmp(current + 0x80, previous + 0x80, 0x4))
 {
  update[0x70] = true;
  memcpy(update + 0x74, current + 0x80, 0x4);
 }
 // The progress kind selects search details, gathering time or the delay before the match starts.
 if (!previous || memcmp(current + 0x54, previous + 0x54, 0x1c))
 {
  update[0x52] = true;
  *(long *)(update + 0x54) = *(const long *)(current + 0x54);
  *(long *)(update + 0x68) = 0;
  *(long *)(update + 0x6c) = 0;
  *(long *)(update + 0x58) = 0;
  *(long *)(update + 0x60) = 0;
  *(long *)(update + 0x5c) = 0;
  *(long *)(update + 0x64) = 0;
  if (*(const long *)(update + 0x54) == 1)
  {
   *(long *)(update + 0x58) = *(const long *)(current + 0x58);
   *(long *)(update + 0x60) = *(const long *)(current + 0x60);
   *(long *)(update + 0x5c) = *(const long *)(current + 0x5c);
   *(long *)(update + 0x64) = *(const long *)(current + 0x64);
  }
  else if (*(const long *)(update + 0x54) == 2) memcpy(update + 0x68, current + 0x68, 4);
  else if (*(const long *)(update + 0x54) == 3) memcpy(update + 0x6c, current + 0x6c, 4);
 }
 if (!previous || current[0x85] != previous[0x85] || memcmp(current + 0x88, previous + 0x88, 0x308))
 {
  update[0x88] = true;
  update[0x89] = current[0x85];
  memcpy(update + 0x8c, current + 0x88, 0x308);
 }
 if (!previous || current[0x70] != previous[0x70] || memcmp(current + 0x78, previous + 0x78, 8))
 {
  update[0x78] = true;
  update[0x79] = current[0x70];
  memcpy(update + 0x80, current + 0x78, 8);
 }
 if (!previous || (*(const long *)(current + 0x390) != *(const long *)(previous + 0x390) || *(const long *)(current + 0x394) != *(const long *)(previous + 0x394)) ||
  strncmp((const char *)current + 0x398, (const char *)previous + 0x398, 0x80))
 {
  update[0x394] = true;
  memcpy(update + 0x398, current + 0x390, 8);
  char *scenario_path = (char *)update + 0x3a0;
  strncpy(scenario_path, (const char *)current + 0x398, 0x80);
  scenario_path[0x7f] = 0;
 }
 if (!previous || (*(const long *)(current + 0x428) != *(const long *)(previous + 0x428) || *(const long *)(current + 0x42c) != *(const long *)(previous + 0x42c)))
 {
  update[0x420] = true;
  memcpy(update + 0x428, current + 0x428, 0x8);
 }
 if (!previous || memcmp(current + 0x430, previous + 0x430, 0x4))
 {
  update[0x430] = true;
  memcpy(update + 0x434, current + 0x430, 0x4);
 }
 if (!previous || memcmp(current + 0x434, previous + 0x434, 0x4))
 {
  update[0x438] = true;
  memcpy(update + 0x43c, current + 0x434, 0x4);
 }
 if (!previous || memcmp(current + 0x438, previous + 0x438, 0x130))
 {
  update[0x440] = true;
  memcpy(update + 0x444, current + 0x438, 0x130);
 }
 if (!previous || wcsncmp((const wchar_t *)(current + 0x568), (const wchar_t *)(previous + 0x568), 32))
 {
  update[0x574] = true;
  wchar_t *updated_name = (wchar_t *)(update + 0x576);
  wcsncpy(updated_name, (const wchar_t *)(current + 0x568), 31);
  updated_name[31] = 0;
 }
 if (!previous || current[0x5a8] != previous[0x5a8] || memcmp(current + 0x5ac, previous + 0x5ac, 0x6c) || memcmp(current + 0x618, previous + 0x618, 0xe40))
 {
  update[0x5b6] = true;
  update[0x5b7] = current[0x5a8];
  memcpy(update + 0x5b8, current + 0x5ac, 0x6c);
  memcpy(update + 0x624, current + 0x618, 0xe40);
 }
 // The separate reference to the baseline matches the original's code.
 const byte *baseline = previous;
 if (!baseline || memcmp(current + 0x29, baseline + 0x29, 0x1))
 {
  update[0x1464] = true;
  memcpy(update + 0x1465, current + 0x29, 0x1);
 }
 if (!baseline || memcmp(current + 0x1458, baseline + 0x1458, 0x2))
 {
  update[0x1466] = true;
  memcpy(update + 0x1468, current + 0x1458, 0x2);
 }
 if (!baseline || current[0x30] != baseline[0x30] || (*(const long *)(current + 0x34) != *(const long *)(baseline + 0x34) || *(const long *)(current + 0x38) != *(const long *)(baseline + 0x38) || *(const long *)(current + 0x3c) != *(const long *)(baseline + 0x3c) || memcmp(current + 0x40, baseline + 0x40, 0xc)))
 {
  update[0x146a] = true;
  update[0x146b] = current[0x30];
  *(long *)(update + 0x146c) = *(const long *)(current + 0x34);
  *(long *)(update + 0x1470) = *(const long *)(current + 0x38);
  *(long *)(update + 0x1474) = *(const long *)(current + 0x3c);
  memcpy(update + 0x1478, current + 0x40, 0xc);
 }
 if (!baseline || current[0x1460] != baseline[0x1460] || memcmp(current + 0x1464, baseline + 0x1464, 0x44))
 {
  update[0x1484] = true;
  update[0x1485] = current[0x1460];
  memcpy(update + 0x1488, current + 0x1464, 0x44);
 }
 if (!baseline || memcmp(current + 0x14a8, baseline + 0x14a8, 0x4))
 {
  update[0x14cc] = true;
  memcpy(update + 0x14d0, current + 0x14a8, 0x4);
 }
}

bool session_peer_map_update_reachable(s_session_member_header *a, s_session_peer_map *map, s_session_member_header *b);
bool session_peer_map_set_connected(s_session_peer_map *map, const s_session_member_header *member, bool connected);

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
 if (!state || state == 10)
 {
  *reason = 1;
 }
 else if (state == 9)
 {
  proceed = true;
 }
 else
 {
  bool invalid = state <= 2 || state > 8;
  if (invalid)
  {
   *reason = 2;
  }
  else if (network_session_has_begun_leaving(session) && !session->is_session_host())
  {
   *reason = 3;
  }
  else if (state == 8)
  {
   silent = true;
   if (sender != NONE)
    acknowledge = true;
  }
  else
  {
   long host = session->member_index;
   const s_session_member_identity *host_identity = (const s_session_member_identity *)&session->members[host];
   s_network_session_member_state *host_state = &session->member_states[host];
   bool identity_equal = memcmp(host_identity, (const byte *)message + 8, 0x24) == 0;
   if (session->is_session_host())
   {
    if (sender == NONE)
    {
     *reason = 5;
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
    if (network_observer_channel_timed_out(session->observer, owner, host_state->channel_index))
    {
     if (identity_equal)
     {
      *reason = 4;
      *has_identity = true;
      *identity = *host_identity;
     }
     else
     {
      *reason = 6;
      *has_identity = true;
      *identity = *host_identity;
     }
    }
    else if (session->membership_version == NONE)
    {
     *reason = 8;
    }
    else if (session->observer->channels[host_state->channel_index].state == 7 && !identity_equal)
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
  if (session->state != 9)
   network_session_enter_state_9(session);
  if (sender == NONE || sender == session->current_member)
  {
   *reason = 9;
  }
  else
  {
   byte received[0xc0];
   s_session_member_header *remote = (s_session_member_header *)&session->members[sender];
   s_session_member_header *local = (s_session_member_header *)&session->members[session->current_member];
   memcpy(received, (const byte *)message + 8, sizeof(received));
   bool better = false;
   bool same = false;
   session_peer_map_update_reachable(local, (s_session_peer_map *)received, remote);
   s_session_peer_transition *transition = (s_session_peer_transition *)&session->state_payload;
   s_session_peer_map *map = (s_session_peer_map *)transition->map;
   session_peer_map_update_reachable(local, map, remote);
   long selected = network_session_find_member(session, (const s_session_member_identity *)(received + 0x24));
   long version = *(long *)(received + 0x48);
   long old_version = *(long *)(transition->map + 0x48);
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
    if (selected == NONE || selected != *(long *)(received + 0x4c))
    {
     dword bit = 1 << sender;
     transition->pending &= ~bit;
     transition->failed |= bit;
     *reason = 7;
     refused = true;
    }
    else if (selected == *(long *)(transition->map + 0x4c))
     same = true;
    else
    {
     long old_count = count_bits(*(dword *)((byte *)map + 0xb8));
     long new_count = count_bits(*(dword *)(received + 0xb8));
     if (new_count > old_count)
      better = true;
     else if (new_count == old_count)
     {
      if (*(long *)(received + 0x50) > *(long *)(transition->map + 0x50))
       better = true;
      else if (*(long *)(received + 0x50) == *(long *)(transition->map + 0x50) &&
       *(long *)(received + 0x4c) < *(long *)(transition->map + 0x4c))
       better = true;
     }
    }
   }
   if (!refused)
   {
    dword bit = 1 << sender;
    transition->pending |= bit;
    transition->failed &= ~bit;
    transition->times[sender] = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
    // A matching proposal counts as agreement. A better proposal replaces the whole map.
    if (same)
    {
     if (session_peer_map_set_connected(map, remote, true))
      transition->selection_time = network_clock_now();
    }
    else if (better)
    {
     memcpy(transition->map, received, sizeof(received));
     transition->selected = selected;
     transition->selection_time = network_clock_now();
     session_peer_map_set_connected(map, local, true);
    }
    result = true;
   }
   if (!same && !better)
   {
    if (session_peer_map_set_connected(map, remote, false))
     transition->selection_time = network_clock_now();
   }
  }
 }
 if (acknowledge)
 {
  s_session_id id = *(s_session_id *)&session->session_id_low;
  if (session->member_states[sender].has_channel)
  {
   if (session->observer->channels[session->member_states[sender].channel_index].state == 7)
    network_observer_send_message(session->observer, session->owner_index, session->member_states[sender].channel_index, false, 18, sizeof(id), &id);
   network_observer_send_message(session->observer, session->owner_index, session->member_states[sender].channel_index, true, 18, sizeof(id), &id);
  }
  session->member_states[sender].last_membership_version = NONE;
  session->member_states[sender].last_parameters_version = NONE;
  session->member_states[sender].needs_reestablishment = true;
  if (session->state == 7)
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
bool __stdcall network_session_handle_parameters_update(c_network_game_session *session, const void *message_)
{
 const byte *message = (const byte *)message_;
 byte parameters[0x14b0];
 bool result = network_session_merge_parameters_update(session, message, parameters);
 if (result)
 {
  memcpy(&session->update_count, parameters, sizeof(parameters));
  if (message[0x10] && message[0x11])
  {
   long reply[4];
   memset(reply, 0, sizeof(reply));
   reply[0] = session->session_id_low;
   reply[1] = session->session_id_high;
   reply[2] = session->type;
   reply[3] = session->mode_change_count;
   network_session_send_to_member(session, session->member_index, 0, 0x24, sizeof(reply), reply);
  }
 }
 else
  network_session_host_lost(session);
 return result;
}

void __stdcall network_session_build_membership_update(c_network_game_session *session, const byte *current, const byte *previous, byte *update);

// The host sends changes only if the last version sent to the peer matches the saved roster.
// Otherwise it sends a full roster. During a host transition it saves the roster but defers sending.
// @retail 0x62640
void network_session_send_membership_updates(c_network_game_session *session)
{
 dword delta_mask = 0;
 dword full_mask = 0;
 byte delta[0x489c];
 byte full[0x489c];
 for (long i = 0; i < session->member_count; i++)
 {
  s_network_session_member_state *state = &session->member_states[i];
  if (state->has_channel && !state->needs_reestablishment && session->observer->channels[state->channel_index].state == 7 &&
   state->last_membership_version != session->membership_version)
  {
   long channel = state->channel_index;
   s_network_observer *observer = session->observer;
   long sequence = state->last_membership_version;
   long owner = session->owner_index;
   if (network_observer_channel_ready(observer, owner, channel, 0x19))
    network_observer_mark_message(observer, owner, channel, 0x19);
   else if (session->state != 8)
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
  network_session_send_to_member(session, j, 0, 0x19, 0x489c, message);
 }
 memcpy(&session->baseline_membership_version, &session->membership_version, 0x2494);
}

// The settings have their own version. A peer can receive a full copy of the settings
// even when it needs only the changes to the roster.
// @retail 0x627e0
void network_session_send_parameters_updates(c_network_game_session *session)
{
 dword delta_mask = 0;
 dword full_mask = 0;
 byte delta[0x14d8];
 byte full[0x14d8];
 for (long i = 0; i < session->member_count; i++)
 {
  s_network_session_member_state *state = &session->member_states[i];
  if (state->has_channel && !state->needs_reestablishment && session->observer->channels[state->channel_index].state == 7 &&
   state->last_parameters_version != session->update_count)
  {
   long channel = state->channel_index;
   s_network_observer *observer = session->observer;
   long sequence = state->last_parameters_version;
   long owner = session->owner_index;
   if (network_observer_channel_ready(observer, owner, channel, 0x21))
    network_observer_mark_message(observer, owner, channel, 0x21);
   else if (session->state != 8)
   {
    if (sequence != NONE && sequence == *(long *)((byte *)session + 0x5e28))
     delta_mask |= 1 << i;
    else
     full_mask |= 1 << i;
   }
  }
 }
 if (full_mask)
  network_session_build_parameters_update(session, (const byte *)&session->update_count, NULL, full);
 if (delta_mask)
  network_session_build_parameters_update(session, (const byte *)&session->update_count, (const byte *)session + 0x5e28, delta);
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
  network_session_send_to_member(session, j, 0, 0x21, 0x14d8, message);
 }
 memcpy((byte *)session + 0x5e28, &session->update_count, 0x14b0);
}

PRIVATE __forceinline bool session_transition_has_timed_out(byte *transition)
{
 long start_time = *(long *)(transition + 8);
 return network_session_time_now() - start_time >= g_network_configuration.host_transition_time;
}

// The new host waits for peers to answer or for the transition to time out. It removes
// departing and unresponsive peers before sending the remaining members a fresh roster and settings.
// @retail 0x61e00
void network_session_update_host_transition(c_network_game_session *session)
{
 network_session_send_host_reestablish(session);
 byte *transition = (byte *)&session->state_payload;
 if ((*(dword *)(transition + 0x10) | *(dword *)(transition + 0x14)) == (1u << session->member_count) - 1 ||
  session_transition_has_timed_out(transition))
 {
  bool leave = *(bool *)transition;
  bool migrate = *(bool *)(transition + 1);
  dword remove = (((1u << session->member_count) - 1) & ~*(dword *)(transition + 0x10)) | *(dword *)(transition + 0x14);
  network_session_enter_state_5(session);
  if (remove)
  {
   for (long i = session->member_count - 1; i >= 0; i--)
    if (i != session->current_member && (remove & (1 << i)))
     network_session_disband_member(session, i);
  }
  network_session_send_membership_updates(session);
  network_session_send_parameters_updates(session);
  if (leave)
   session->leave(false);
  else if (migrate)
   network_session_host_leave(session, false, NONE);
 }
}

struct s_membership_update_snapshot
{
	long update;
	long host;
	long member_count;
	s_session_member members[16];
	long player_count;
	dword player_mask;
	s_network_session_player players[16];
};

struct s_membership_member_change
{
	short old_index;
	short new_index;
	dword words[9];
	bool has_properties;
	bool properties_valid;
	byte unknown2a[2];
	s_session_parameters_update properties;
};

struct s_membership_player_change
{
	short player_index;
	short type;
	dword xuid[3];
	short member_index;
	short slot;
	byte unknown14[4];
	long controller_index;
	byte properties18[0x90];
	byte propertiesa8[0x90];
	long voice_flags;
};

struct s_membership_update
{
	byte unknown00[8];
	long version;
	long base;
	short member_change_count;
	short player_change_count;
	s_membership_member_change member_changes[32];
	s_membership_player_change player_changes[32];
	// The host field in the update carries the leader's index.
	bool has_host;
	byte unknown4895[3];
	long host;
};

// The peer moves members and channels to their new indices and updates each player's member index.
// A mismatched base version counts as a lost host. An inconsistent roster closes the session.
// @retail 0x5cb80
bool __stdcall network_session_handle_membership_update(c_network_game_session *session, const void *message)
{
	const s_membership_update *update = (const s_membership_update *)message;
	bool result = update->base == NONE || update->base == session->membership_version;
	if (result)
	{
		s_membership_update_snapshot previous;
		memcpy(&previous, &session->membership_version, sizeof(previous));
		s_network_session_member_state previous_states[16];
		memcpy(previous_states, session->member_states, sizeof(previous_states));
		session->membership_version = update->version;
		session->membership_change_count++;
		dword added = 0;
		dword moved = 0;
		dword removed = 0;
		dword retained = 0;
		long old_to_new[16];
		memset(old_to_new, NONE, sizeof(old_to_new));
		if (update->base != NONE)
			for (long member_index = 0; member_index < session->member_count; member_index++)
				old_to_new[member_index] = member_index;
		long i;
		long count = update->member_change_count;
		// Mapping the indices before moving records lets a new member reuse a vacated index.
		for (i = 0; result && i < count; i++)
		{
			const s_membership_member_change *change = &update->member_changes[i];
			if (change->old_index == NONE)
			{
				if (change->new_index < 0 || change->new_index >= 16 || !change->has_properties)
				{
					result = false;
					break;
				}
			}
			else if (change->new_index == NONE)
			{
				if (update->base == NONE || change->old_index < 0 || change->old_index >= previous.member_count ||
					change->has_properties || memcmp(previous.members[change->old_index].words, change->words, 0x24) ||
					old_to_new[change->old_index] != change->old_index)
				{
					result = false;
					break;
				}
				old_to_new[change->old_index] = NONE;
			}
			else
			{
				if (update->base == NONE || change->old_index < 0 || change->old_index >= previous.member_count ||
					change->new_index < 0 || change->new_index >= 16 ||
					memcmp(previous.members[change->old_index].words, change->words, 0x24) ||
					old_to_new[change->old_index] != change->old_index)
				{
					result = false;
					break;
				}
				old_to_new[change->old_index] = change->new_index;
			}
		}
		if (result)
		{
			if (update->base != NONE)
				retained = (1 << previous.member_count) - 1;
			for (i = 0; result && i < update->member_change_count; i++)
			{
				const s_membership_member_change *change = &update->member_changes[i];
				bool valid = false;
				if (change->old_index == NONE)
				{
					if (change->new_index >= 0 && change->new_index < 16 && change->has_properties)
					{
						s_session_member *member = &session->members[change->new_index];
						bool occupied = false;
						if (update->base != NONE)
							for (long j = 0; j < previous.member_count; j++)
								if (old_to_new[j] == change->new_index)
									occupied = true;
						if (!occupied)
						{
							memset(member, 0, sizeof(*member));
							member->properties_valid = change->properties_valid;
							memcpy(member->words, change->words, 0x24);
							memset(member->player_indices, NONE, sizeof(member->player_indices));
							session_parameters_apply_update(&member->properties, &change->properties);
							added |= 1 << change->new_index;
							valid = true;
						}
					}
				}
				else if (change->new_index == NONE)
				{
					if (update->base != NONE && change->old_index >= 0 && change->old_index < previous.member_count &&
						!change->has_properties && !memcmp(previous.members[change->old_index].words, change->words, 0x24))
					{
						removed |= 1 << change->old_index;
						retained &= ~(1 << change->old_index);
						valid = true;
					}
				}
				else
				{
					if (update->base != NONE && change->old_index >= 0 && change->old_index < previous.member_count &&
						change->new_index >= 0 && change->new_index < 16)
					{
						const s_session_member *previous_member = &previous.members[change->old_index];
						if (!memcmp(previous_member->words, change->words, 0x24))
						{
							s_session_member *member = &session->members[change->new_index];
							if (change->old_index != change->new_index)
								*member = *previous_member;
							if (change->has_properties)
							{
								member->properties_valid = change->properties_valid;
								session_parameters_apply_update(&member->properties, &change->properties);
							}
							if (change->old_index != change->new_index)
							{
								old_to_new[change->old_index] = change->new_index;
								moved |= 1 << change->new_index;
								retained &= ~(1 << change->old_index);
							}
							valid = change->has_properties || change->old_index != change->new_index;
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
			if (update->base == NONE)
			{
				count = update->member_change_count;
				if (added == (dword)((1 << count) - 1))
				{
					session->member_count = count;
					for (long previous_index = 0; previous_index < previous.member_count; previous_index++)
					{
						for (long j = 0; j < session->member_count; j++)
							if (!memcmp(previous.members[previous_index].words, session->members[j].words, 0x24))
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
				for (long member_index = 0; member_index < 16; member_index++)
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
					first_free = 16;
				session->member_count = first_free;
			}
		}
		if (result)
		{
			// Channels and pending acknowledgements follow members to their new indices.
			long new_to_old[16];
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
			if (old_to_new[session->member_index] == NONE)
				result = false;
			else
				session->member_index = old_to_new[session->member_index];
			if (old_to_new[session->current_member] == NONE)
				result = false;
			else
				session->current_member = old_to_new[session->current_member];
			if (update->base != NONE)
			{
				for (long player_index = 0; player_index < 16; player_index++)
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
			if (update->base == NONE && !update->has_host)
				result = false;
			else if (update->has_host)
			{
				long host = update->host;
				if (host < 0 || host >= session->member_count)
					result = false;
				else
					session->leader_index = host;
			}
		}
		if (result)
		{
			if (update->base == NONE)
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
				if (change->player_index < 0 || change->player_index >= 16)
					result = false;
				else
				{
					switch (change->type)
					{
					case 0:
					{
						long player_index = change->player_index;
						if (session->player_mask & (1 << player_index))
							network_session_remove_player(session, player_index);
						else
							result = false;
						break;
					}
					case 1:
					{
						long player_index = change->player_index;
						const XUID *id = (const XUID *)&change->xuid;
						if ((session->player_mask & (1 << player_index)) || change->member_index < 0 ||
							change->member_index >= session->member_count || change->slot < 0 || change->slot >= 4 ||
							session->members[change->member_index].player_indices[change->slot] != NONE ||
							network_session_find_player(session, (const dword *)id) != NONE)
							result = false;
						else
							network_session_add_player(session, change->member_index, id, player_index, change->slot);
						if (!result)
							break;
					}
					// A successful addition also applies the player's properties.
					case 2:
					{
						long player_index = change->player_index;
						if (session->player_mask & (1 << player_index))
						{
							s_network_session_player *player = &session->players[player_index];
							player->controller_index = change->controller_index;
							memcpy(player->requested_properties, change->properties18, 0x90);
							memcpy(player->assigned_properties, change->propertiesa8, 0x90);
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

void network_session_expire_reservations(c_network_game_session *session);

// Each tick advances the session state before checking for lost channels. Peers keep their
// clocks in sync with the host, which expires reservations and sends roster and settings updates.
// @retail 0x5a090
void network_session_run_state(c_network_game_session *session)
{
 if (session->state != 0 && session->state != 10)
 {
  switch (session->state)
  {
  case 1: network_session_update_joining(session); break;
  case 2: network_session_update_leaving_join_timeout(session); break;
  case 4: network_session_update_leaving_timeout(session); break;
  case 6: network_session_close(session); break;
  case 7: network_session_update_host_handoff(session); break;
  case 8: network_session_update_host_transition(session); break;
  case 9: network_session_update_election(session); break;
  }
  if (session->is_session_host())
  {
   network_session_expire_reservations(session);
   if (session->state != 7 && session->state != 6 && session->state != 8)
   {
    for (long i = 0; i < session->member_count; i++)
    {
     s_network_session_member_state *member = &session->member_states[i];
     if (member->has_channel && session->observer->channels[member->channel_index].state == 1)
      network_session_disband_member(session, i);
    }
   }
  }
  else
  {
   if ((session->state > 2 && session->state <= 8))
   {
    if (session->observer->channels[session->member_states[session->member_index].channel_index].state == 1)
     network_session_host_lost(session);
    if ((session->state > 2 && session->state <= 8)) network_session_send_time_synchronize(session);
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
