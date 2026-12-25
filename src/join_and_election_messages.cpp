// @flags /O2 /Gr
/* These messages let players join and leave a session, agree on a new host and synchronize clocks.
   The message table pairs each message type with the functions that pack and unpack it. */

#include "base_definitions.h"
#include "bitstream.h"
#include "globals.h"
#include "network_message_types.h"
#include <string.h>
#include <xtl.h>

enum
{
	k_session_id_size = 8,
	k_session_id_bits = 64,
	k_join_nonce_size = 8,
	k_join_nonce_bits = 64,
	k_network_identity_size = 12,
	k_network_identity_bits = 96,
	k_member_identity_size = 0x24,
	k_member_identity_bits = 288,
	k_machine_address_size = 6,
	k_machine_address_bits = 48,
	k_bandwidth_estimate_size = 4,
	k_maximum_session_players = 16,
	k_maximum_election_peers = 16,
	k_dword_bits = 32,
	k_protocol_version_bits = 16,
	k_player_count_bits = 5,
	k_hopper_level_encoded_bits = 8,
	k_hopper_rating_encoded_bits = 31,
	k_join_type_bits = 2,
	k_hopper_level_bits = 7,
	k_join_refuse_reason_bits = 4,
	k_member_index_bits = 4,
	k_peer_count_bits = 5,
	k_peer_mask_bits = 16,
	k_election_refuse_reason_bits = 4,
	k_time_synchronize_type_bits = 1,
	_join_type_matchmaking = 2,
	_election_refuse_none = 0,
	k_election_refuse_reason_count = 11
};

enum e_time_synchronize_type
{
	_time_synchronize_request = 0,
	_time_synchronize_reply = 1,
	k_time_synchronize_type_count
};

/* The id holds protocol version 2. The three eight-byte fields identify the destination session
   (nonce), the join request for retries and cancellation (nonce2) and the joining party (nonce3).
   player_indices and player_values hold each player's matchmaking level and rating.
   address0 through address3 hold downstream bandwidth, upstream bandwidth, search time and median
   round-trip time. xnaddr holds the optional common group ID and session_data the member identity. */
struct s_message_join_request
{
	word id;
	byte unknown02[2];
	byte nonce[k_session_id_size];
	long player_count;
	byte players[k_maximum_session_players][k_network_identity_size];
	long player_indices[k_maximum_session_players];
	long player_values[k_maximum_session_players];
	byte nonce3[k_session_id_size];
	/* A request to reserve slots uses secure_address for the timeout in milliseconds.
	   A timeout of NONE keeps the reservations from expiring. */
	bool has_secure_address;
	byte unknown159[3];
	dword secure_address;
	long join_type;
	dword address0;
	dword address1;
	dword address2;
	dword address3;
	long average_level;
	long maximum_level;
	long minimum_level;
	byte xnaddr[k_network_identity_size];
	byte nonce2[k_join_nonce_size];
	byte session_data[k_member_identity_size];
};

struct s_message_join_abort
{
	byte nonce[k_session_id_size];
	byte nonce2[k_join_nonce_size];
};

struct s_message_join_refuse
{
	byte nonce[k_session_id_size];
	long reason;
};

/* Leave and session control messages carry just the 64-bit session ID. The handoff, election
   and clock messages below also start with it. */
struct s_session_id_message
{
	byte session_id[k_session_id_size];
};

/* Peers echo the proposed host identity and member index. */
struct s_handoff_message
{
	byte session_id[k_session_id_size];
	byte address[k_member_identity_size];
	short proposed_host_member_index;
};

/* A peer can recognize the sender and separately identify the current host. */
struct s_host_decline_message
{
	byte session_id[k_session_id_size];
	bool has_reason;
	bool recognizes_sender;
	bool has_address;
	byte unknownb;
	byte address[k_member_identity_size];
};

/* The previous and proposed host identities precede the bandwidth estimate.
   Each bit in mask0 marks a reachable machine in peers.
   The same bit in mask1 records agreement on the proposed host. */
struct s_election_message
{
	byte session_id[k_session_id_size];
	byte address0[k_member_identity_size];
	byte address1[k_member_identity_size];
	dword membership_version;
	dword host_member_index;
	byte bandwidth_estimate[k_bandwidth_estimate_size];
	long peer_count;
	byte peers[k_maximum_election_peers][k_machine_address_size];
	dword mask0;
	dword mask1;
};

struct s_election_refuse_message
{
	byte session_id[k_session_id_size];
	long reason;
	bool has_address;
	byte address[k_member_identity_size];
};

struct s_time_synchronize_message
{
	byte session_id[k_session_id_size];
	dword peer_send_time;
	dword peer_receive_time;
	dword host_receive_time;
	dword host_send_time;
	word type;
};

/* In the original, messages carrying just a session ID share the code of leave_session_encode.
   Their decoders share the code of leave_session_decode or session_disband_decode. */
#define SESSION_ID_ENCODE(name) \
	void __stdcall name##_encode(s_bitstream *stream, long size, s_session_id_message const *message) \
	{ \
		bitstream_write_buffer(stream, message, k_session_id_bits); \
	}

#define LEAVE_DECODE(name) \
	bool __stdcall name##_decode(s_bitstream *stream, long size, s_session_id_message *message) \
	{ \
		bitstream_read_buffer(stream, message->session_id, k_session_id_bits); \
		bool result = !stream_overflowed(stream); \
		return result; \
	}

#define SESSION_CONTROL_DECODE(name) \
	bool __stdcall name##_decode(s_bitstream *stream, long size, s_session_id_message *message) \
	{ \
		bitstream_read_buffer(stream, message->session_id, k_session_id_bits); \
		if (!stream_overflowed(stream)) \
			return true; \
		return false; \
	}

static inline bool mask_fits(dword mask, dword count)
{
	return count >= k_dword_bits || (mask >> count) == 0;
}

// Adding one to each player level and rating lets zero stand for NONE on the wire.
// Only matchmaking joins include group levels, bandwidth, timing and an optional group ID.
// @retail 0x000acc20
void __stdcall message_join_request_encode(s_bitstream *stream, long size, s_message_join_request *message)
{
	stream_write_checked(stream, message->id, k_protocol_version_bits);
	bitstream_write_buffer(stream, &message->nonce, k_session_id_bits);
	bitstream_write_buffer(stream, &message->nonce2, k_join_nonce_bits);
	bitstream_write_buffer(stream, &message->nonce3, k_session_id_bits);
	bitstream_write_buffer(stream, &message->session_data, k_member_identity_bits);
	stream_write_checked(stream, message->player_count, k_player_count_bits);
	for (long i = 0; i < message->player_count; i++)
	{
		bitstream_write_buffer(stream, &message->players[i], k_network_identity_bits);
		stream_write_checked(stream, message->player_indices[i] + 1, k_hopper_level_encoded_bits);
		stream_write_checked(stream, message->player_values[i] + 1, k_hopper_rating_encoded_bits);
	}
	stream_write_bit(stream, message->has_secure_address);
	if (message->has_secure_address)
		bitstream_write_buffer(stream, &message->secure_address, k_dword_bits);
	stream_write_checked(stream, message->join_type, k_join_type_bits);
	if (message->join_type == _join_type_matchmaking)
	{
		stream_write_checked(stream, message->average_level, k_hopper_level_bits);
		stream_write_checked(stream, message->maximum_level, k_hopper_level_bits);
		stream_write_checked(stream, message->minimum_level, k_hopper_level_bits);
		bitstream_write_buffer(stream, &message->address0, k_dword_bits);
		bitstream_write_buffer(stream, &message->address1, k_dword_bits);
		bitstream_write_buffer(stream, &message->address3, k_dword_bits);
		bitstream_write_buffer(stream, &message->address2, k_dword_bits);
		bool has_xnaddr = memcmp(&message->xnaddr, g_network_empty_identifier, sizeof(message->xnaddr)) != 0;
		stream_write_bit(stream, has_xnaddr);
		if (has_xnaddr)
			bitstream_write_buffer(stream, &message->xnaddr, k_network_identity_bits);
	}
}

// For matchmaking joins, an absent group ID clears xnaddr. Other join types leave it untouched.
// @retail 0x000acfa0
bool __stdcall message_join_request_decode(s_bitstream *stream, long size, s_message_join_request *message)
{
	message->id = (word)bitstream_read_number(stream, k_protocol_version_bits);
	bitstream_read_buffer(stream, &message->nonce, k_session_id_bits);
	bitstream_read_buffer(stream, &message->nonce2, k_join_nonce_bits);
	bitstream_read_buffer(stream, &message->nonce3, k_session_id_bits);
	bitstream_read_buffer(stream, &message->session_data, k_member_identity_bits);
	message->player_count = bitstream_read_number(stream, k_player_count_bits);
	for (long i = 0; i < message->player_count; i++)
	{
		bitstream_read_buffer(stream, &message->players[i], k_network_identity_bits);
		message->player_indices[i] = bitstream_read_number(stream, k_hopper_level_encoded_bits) - 1;
		message->player_values[i] = bitstream_read_number(stream, k_hopper_rating_encoded_bits) - 1;
	}
	message->has_secure_address = stream_read_bit(stream);
	if (message->has_secure_address)
		bitstream_read_buffer(stream, &message->secure_address, k_dword_bits);
	message->join_type = bitstream_read_number(stream, k_join_type_bits);
	if (message->join_type == _join_type_matchmaking)
	{
		message->average_level = bitstream_read_number(stream, k_hopper_level_bits);
		message->maximum_level = bitstream_read_number(stream, k_hopper_level_bits);
		message->minimum_level = bitstream_read_number(stream, k_hopper_level_bits);
		bitstream_read_buffer(stream, &message->address0, k_dword_bits);
		bitstream_read_buffer(stream, &message->address1, k_dword_bits);
		bitstream_read_buffer(stream, &message->address3, k_dword_bits);
		bitstream_read_buffer(stream, &message->address2, k_dword_bits);
		if (stream_read_bit(stream))
			bitstream_read_buffer(stream, &message->xnaddr, k_network_identity_bits);
		else
			memset(&message->xnaddr, 0, sizeof(message->xnaddr));
	}
	if (stream_overflowed(stream) || message->player_count < 0)
		return false;
	return true;
}

// @retail 0x000ad1c0
void __stdcall message_join_abort_encode(s_bitstream *stream, long size, s_message_join_abort *message)
{
	bitstream_write_buffer(stream, &message->nonce, k_session_id_bits);
	bitstream_write_buffer(stream, &message->nonce2, k_join_nonce_bits);
}

// @retail 0x000ad1e0
bool __stdcall message_join_abort_decode(s_bitstream *stream, long size, s_message_join_abort *message)
{
	bitstream_read_buffer(stream, &message->nonce, k_session_id_bits);
	bitstream_read_buffer(stream, &message->nonce2, k_join_nonce_bits);
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// The host uses reason 2 for privacy, 3 for an unavailable host and 4 for lack of space.
// @retail 0x000ad230
void __stdcall message_join_refuse_encode(s_bitstream *stream, long size, s_message_join_refuse *message)
{
	bitstream_write_buffer(stream, &message->nonce, k_session_id_bits);
	stream_write_checked(stream, message->reason, k_join_refuse_reason_bits);
}

// @retail 0x000ad290
bool __stdcall message_join_refuse_decode(s_bitstream *stream, long size, s_message_join_refuse *message)
{
	bitstream_read_buffer(stream, &message->nonce, k_session_id_bits);
	message->reason = bitstream_read_number(stream, k_join_refuse_reason_bits);
	return stream_overflowed(stream) ? false : true;
}

// @retail 0xad2e0
bool __stdcall leave_session_decode(s_bitstream *stream, long size, s_session_id_message *message)
{
	bitstream_read_buffer(stream, message->session_id, k_session_id_bits);
	bool result = !stream_overflowed(stream);
	return result;
}

// @retail 0xad320
void __stdcall handoff_encode(s_bitstream *stream, long size, s_handoff_message const *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	stream_write_checked(stream, message->proposed_host_member_index, k_member_index_bits);
	bitstream_write_buffer(stream, message->address, k_member_identity_bits);
}

// @retail 0xad390
bool __stdcall handoff_decode(s_bitstream *stream, long size, s_handoff_message *message)
{
	bitstream_read_buffer(stream, message->session_id, k_session_id_bits);
	message->proposed_host_member_index = (short)bitstream_read_number(stream, k_member_index_bits);
	bitstream_read_buffer(stream, message->address, k_member_identity_bits);
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// @retail 0xad3f0
bool __stdcall session_disband_decode(s_bitstream *stream, long size, s_session_id_message *message)
{
	bitstream_read_buffer(stream, message->session_id, k_session_id_bits);
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// @retail 0xad430
void __stdcall host_decline_encode(s_bitstream *stream, long size, s_host_decline_message const *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	stream_write_bit(stream, message->has_reason);
	if (message->has_reason)
	{
		stream_write_bit(stream, message->recognizes_sender);
		stream_write_bit(stream, message->has_address);
		if (message->has_address)
			bitstream_write_buffer(stream, message->address, k_member_identity_bits);
	}
}

// @retail 0xad530
bool __stdcall host_decline_decode(s_bitstream *stream, long size, s_host_decline_message *message)
{
	bitstream_read_buffer(stream, message->session_id, k_session_id_bits);
	message->has_reason = bitstream_read_flag(stream);
	if (message->has_reason)
	{
		message->recognizes_sender = bitstream_read_flag(stream);
		message->has_address = bitstream_read_flag(stream);
		if (message->has_address)
			bitstream_read_buffer(stream, message->address, k_member_identity_bits);
	}
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// @retail 0xad5a0
void __stdcall leave_session_encode(s_bitstream *stream, long size, s_session_id_message const *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
}

// @retail 0xad5c0
void __stdcall election_encode(s_bitstream *stream, long size, s_election_message const *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	bitstream_write_buffer(stream, message->address0, k_member_identity_bits);
	bitstream_write_buffer(stream, message->address1, k_member_identity_bits);
	bitstream_write_number(stream, message->membership_version, k_dword_bits);
	stream_write_checked(stream, message->host_member_index, k_member_index_bits);
	bitstream_write_buffer(stream, message->bandwidth_estimate, k_dword_bits);
	stream_write_checked(stream, message->peer_count, k_peer_count_bits);
	for (long index = 0; index < message->peer_count; index++)
		bitstream_write_buffer(stream, message->peers[index], k_machine_address_bits);
	stream_write_checked(stream, message->mask0, k_peer_mask_bits);
	stream_write_checked(stream, message->mask1, k_peer_mask_bits);
}

// A proposal can list up to 16 machines. Both masks must refer only to machines in that list.
// @retail 0xad710
bool __stdcall election_decode(s_bitstream *stream, long size, s_election_message *message)
{
	bool valid = true;
	bitstream_read_buffer(stream, message->session_id, k_session_id_bits);
	bitstream_read_buffer(stream, message->address0, k_member_identity_bits);
	bitstream_read_buffer(stream, message->address1, k_member_identity_bits);
	message->membership_version = bitstream_read_number(stream, k_dword_bits);
	message->host_member_index = bitstream_read_number(stream, k_member_index_bits);
	bitstream_read_buffer(stream, message->bandwidth_estimate, k_dword_bits);
	message->peer_count = bitstream_read_number(stream, k_peer_count_bits);
	if (message->peer_count >= 0 && (dword)message->peer_count <= k_maximum_election_peers)
	{
		for (long index = 0; index < message->peer_count; index++)
			bitstream_read_buffer(stream, message->peers[index], k_machine_address_bits);
	}
	else
		valid = false;
	message->mask0 = bitstream_read_number(stream, k_peer_mask_bits);
	message->mask1 = bitstream_read_number(stream, k_peer_mask_bits);
	if (valid && !stream_overflowed(stream))
	{
		if (mask_fits(message->mask0, message->peer_count) && mask_fits(message->mask1, message->peer_count))
			return true;
	}
	return false;
}

// @retail 0xad820
void __stdcall election_refuse_encode(s_bitstream *stream, long size, s_election_refuse_message const *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	stream_write_checked(stream, message->reason, k_election_refuse_reason_bits);
	stream_write_bit(stream, message->has_address);
	if (message->has_address)
		bitstream_write_buffer(stream, message->address, k_member_identity_bits);
}

// Only reasons 1 through 10 are valid. A refusal can also identify the host the sender recognizes.
// @retail 0xad8d0
bool __stdcall election_refuse_decode(s_bitstream *stream, long size, s_election_refuse_message *message)
{
	bitstream_read_buffer(stream, message->session_id, k_session_id_bits);
	message->reason = bitstream_read_number(stream, k_election_refuse_reason_bits);
	message->has_address = bitstream_read_flag(stream);
	if (message->has_address)
		bitstream_read_buffer(stream, message->address, k_member_identity_bits);
	if (!stream_overflowed(stream) && message->reason > _election_refuse_none && message->reason < k_election_refuse_reason_count)
		return true;
	return false;
}

// The peer sends its local time in a request. The host echoes it in a reply
// with its receive and send times on the session clock. All times are in milliseconds.
// @retail 0xad940
void __stdcall time_synchronize_encode(s_bitstream *stream, long size, s_time_synchronize_message const *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
	stream_write_checked(stream, message->type, k_time_synchronize_type_bits);
	switch (message->type)
	{
	case _time_synchronize_request:
	{
		dword time = GetTickCount();
		bitstream_write_number(stream, time, k_dword_bits);
		return;
	}
	case _time_synchronize_reply:
	{
		dword time = network_session_time_since_start((const s_session_id *)message);
		bitstream_write_number(stream, message->peer_send_time, k_dword_bits);
		bitstream_write_number(stream, message->host_receive_time, k_dword_bits);
		bitstream_write_number(stream, time, k_dword_bits);
		return;
	}
	default:
		__assume(0);
	}
}

// The receiver supplies its own arrival time. The fourth timestamp lets the peer estimate
// the clock offset from both directions of the exchange. The decoder checks for overflow
// after reading the message type and does not check again after reading the timestamps.
// @retail 0xad9e0
bool __stdcall time_synchronize_decode(s_bitstream *stream, long size, s_time_synchronize_message *message)
{
	bitstream_read_buffer(stream, message->session_id, k_session_id_bits);
	message->type = (word)bitstream_read_number(stream, k_time_synchronize_type_bits);
	bool result = !stream_overflowed(stream) && message->type < k_time_synchronize_type_count;
	if (result)
	{
		switch (message->type)
		{
		case _time_synchronize_request:
			message->peer_send_time = bitstream_read_number(stream, k_dword_bits);
			message->peer_receive_time = NONE;
			message->host_receive_time = network_session_time_since_start((const s_session_id *)message);
			message->host_send_time = NONE;
			break;
		case _time_synchronize_reply:
			message->peer_send_time = bitstream_read_number(stream, k_dword_bits);
			message->peer_receive_time = GetTickCount();
			message->host_receive_time = bitstream_read_number(stream, k_dword_bits);
			message->host_send_time = bitstream_read_number(stream, k_dword_bits);
			break;
		default:
			__assume(0);
		}
	}
	return result;
}

// The comparison callback for clock messages clears all four timestamps to NONE.
// @retail 0xada90
bool __stdcall time_synchronize_clear(s_bitstream *stream, long unknown, s_time_synchronize_message *message)
{
	memset(&message->peer_send_time, 0xff, 2 * sizeof(dword));
	memset(&message->host_receive_time, 0xff, 2 * sizeof(dword));
	return true;
}

SESSION_ID_ENCODE(leave_acknowledge)
SESSION_ID_ENCODE(session_disband)
SESSION_ID_ENCODE(session_boot)
SESSION_ID_ENCODE(host_transition)
SESSION_ID_ENCODE(host_reestablish)
SESSION_ID_ENCODE(peer_reestablish)
SESSION_ID_ENCODE(peer_establish)

LEAVE_DECODE(leave_acknowledge)

SESSION_CONTROL_DECODE(session_boot)
SESSION_CONTROL_DECODE(host_transition)
SESSION_CONTROL_DECODE(host_reestablish)
SESSION_CONTROL_DECODE(peer_reestablish)
SESSION_CONTROL_DECODE(peer_establish)

// The registered sizes describe the records in memory. The number of bits sent depends on their fields.
// @retail 0xadab0
void network_message_join_and_host_messages(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_join_request, "join-request", sizeof(s_message_join_request), message_join_request_encode, message_join_request_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_join_abort, "join-abort", sizeof(s_message_join_abort), message_join_abort_encode, message_join_abort_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_join_refuse, "join-refuse", sizeof(s_message_join_refuse), message_join_refuse_encode, message_join_refuse_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_leave_session, "leave-session", sizeof(s_session_id_message), leave_session_encode, leave_session_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_leave_acknowledge, "leave-acknowledge", sizeof(s_session_id_message), leave_acknowledge_encode, leave_acknowledge_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_session_disband, "session-disband", sizeof(s_session_id_message), session_disband_encode, session_disband_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_session_boot, "session-boot", sizeof(s_session_id_message), session_boot_encode, session_boot_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_handoff, "host-handoff", sizeof(s_handoff_message), handoff_encode, handoff_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_peer_handoff, "peer-handoff", sizeof(s_handoff_message), handoff_encode, handoff_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_transition, "host-transition", sizeof(s_session_id_message), host_transition_encode, host_transition_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_reestablish, "host-reestablish", sizeof(s_session_id_message), host_reestablish_encode, host_reestablish_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_decline, "host-decline", sizeof(s_host_decline_message), host_decline_encode, host_decline_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_peer_reestablish, "peer-reestablish", sizeof(s_session_id_message), peer_reestablish_encode, peer_reestablish_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_peer_establish, "peer-establish", sizeof(s_session_id_message), peer_establish_encode, peer_establish_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_election, "election", sizeof(s_election_message), election_encode, election_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_election_refuse, "election-refuse", sizeof(s_election_refuse_message), election_refuse_encode, election_refuse_decode);
	collection->network_message_set_definition(_network_message_type_time_synchronize, "time-synchronize", 0, sizeof(s_time_synchronize_message), sizeof(s_time_synchronize_message),
		(t_message_encode)time_synchronize_encode, (t_message_decode)time_synchronize_decode, (t_message_compare)time_synchronize_clear);
}
