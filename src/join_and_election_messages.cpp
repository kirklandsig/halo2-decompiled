// @flags /O2 /Gr
/* These messages let players join and leave a session, agree on a new host and synchronize clocks.
   The message table pairs each message type with the functions that pack and unpack it. */

#include "base_definitions.h"
#include "bitstream.h"
#include "globals.h"
#include "network_message_types.h"
#include <string.h>
#include <xtl.h>

/* The id holds protocol version 2. The three eight-byte fields identify the destination session
   (nonce), the join request for retries and cancellation (nonce2) and the joining party (nonce3). */
struct s_message_join_request
{
	word id;
	byte unknown02[2];
	byte nonce[8];
	long player_count;
	byte players[16][12];
	long player_indices[16];
	long player_values[16];
	byte nonce3[8];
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
	byte xnaddr[12];
	byte nonce2[8];
	byte session_data[36];
};

struct s_message_join_abort
{
	byte nonce[8];
	byte nonce2[8];
};

struct s_message_join_refuse
{
	byte nonce[8];
	long reason;
};

/* Leave and session control messages carry just the 64-bit session ID. The handoff, election
   and clock messages below also start with it. */
struct s_session_id_message
{
	byte session_id[8];
};

/* The host proposes a successor and peers echo the proposal. In both messages peer_count
   holds the proposed host's member index and address holds its identity. */
struct s_handoff_message
{
	byte session_id[8];
	byte address[0x24];
	short peer_count;
};

/* When a peer declines, has_address_flag reports whether it recognizes the sender.
   The separate has_address flag tells whether the reply identifies the current host. */
struct s_host_decline_message
{
	byte session_id[8];
	bool has_reason;
	bool has_address_flag;
	bool has_address;
	byte unknownb;
	byte address[0x24];
};

/* The first two identities name the previous and proposed hosts. The four bytes of address2
   hold the candidate's bandwidth estimate. Each bit in mask0 marks a reachable machine in peers.
   The same bit in mask1 records agreement on the proposed host. */
struct s_election_message
{
	byte session_id[8];
	byte address0[0x24];
	byte address1[0x24];
	dword membership_version;
	dword host_member_index;
	byte address2[4];
	long peer_count;
	byte peers[0x10][6];
	dword mask0;
	dword mask1;
};

struct s_election_refuse_message
{
	byte session_id[8];
	long reason;
	bool has_address;
	byte address[0x24];
};

struct s_time_synchronize_message
{
	byte session_id[8];
	dword peer_send_time;
	dword peer_receive_time;
	dword host_receive_time;
	dword host_send_time;
	word type;
};

/* In the original, messages carrying just a session ID share the code of leave_session_encode.
   Their decoders share the code of leave_session_decode or session_disband_decode. */
#define SESSION_ID_ENCODE(name) \
	void __stdcall name##_encode(s_bitstream *stream, long unknown, s_session_id_message const *message) \
	{ \
		bitstream_write_buffer(stream, message, 0x40); \
	}

#define LEAVE_DECODE(name) \
	bool __stdcall name##_decode(s_bitstream *stream, long unknown, s_session_id_message *message) \
	{ \
		bitstream_read_buffer(stream, message->session_id, 0x40); \
		bool result = !stream_overflowed(stream); \
		return result; \
	}

#define SESSION_CONTROL_DECODE(name) \
	bool __stdcall name##_decode(s_bitstream *stream, long unknown, s_session_id_message *message) \
	{ \
		bitstream_read_buffer(stream, message->session_id, 0x40); \
		if (!stream_overflowed(stream)) \
			return true; \
		return false; \
	}

static inline bool mask_fits(dword mask, dword count)
{
	return count >= 32 || (mask >> count) == 0;
}

// Adding one to each player index and value lets zero stand for NONE in the message.
// Only join type 2 includes player levels and an optional 12-byte identifier.
// @retail 0x000acc20
void __stdcall message_join_request_encode(s_bitstream *stream, long size, s_message_join_request *message)
{
	stream_write_checked(stream, message->id, 16);
	bitstream_write_buffer(stream, &message->nonce, 64);
	bitstream_write_buffer(stream, &message->nonce2, 64);
	bitstream_write_buffer(stream, &message->nonce3, 64);
	bitstream_write_buffer(stream, &message->session_data, 288);
	stream_write_checked(stream, message->player_count, 5);
	for (long i = 0; i < message->player_count; i++)
	{
		bitstream_write_buffer(stream, &message->players[i], 96);
		stream_write_checked(stream, message->player_indices[i] + 1, 8);
		stream_write_checked(stream, message->player_values[i] + 1, 31);
	}
	stream_write_bit(stream, message->has_secure_address);
	if (message->has_secure_address)
		bitstream_write_buffer(stream, &message->secure_address, 32);
	stream_write_checked(stream, message->join_type, 2);
	if (message->join_type == 2)
	{
		stream_write_checked(stream, message->average_level, 7);
		stream_write_checked(stream, message->maximum_level, 7);
		stream_write_checked(stream, message->minimum_level, 7);
		bitstream_write_buffer(stream, &message->address0, 32);
		bitstream_write_buffer(stream, &message->address1, 32);
		bitstream_write_buffer(stream, &message->address3, 32);
		bitstream_write_buffer(stream, &message->address2, 32);
		bool has_xnaddr = memcmp(&message->xnaddr, g_network_empty_identifier, sizeof(message->xnaddr)) != 0;
		stream_write_bit(stream, has_xnaddr);
		if (has_xnaddr)
			bitstream_write_buffer(stream, &message->xnaddr, 96);
	}
}

// For join type 2, an absent identifier clears xnaddr. Other join types leave it untouched.
// The decoder checks for overflow and a negative player count after reading the request.
// @retail 0x000acfa0
bool __stdcall message_join_request_decode(s_bitstream *stream, long size, s_message_join_request *message)
{
	message->id = (word)bitstream_read_number(stream, 16);
	bitstream_read_buffer(stream, &message->nonce, 64);
	bitstream_read_buffer(stream, &message->nonce2, 64);
	bitstream_read_buffer(stream, &message->nonce3, 64);
	bitstream_read_buffer(stream, &message->session_data, 288);
	message->player_count = bitstream_read_number(stream, 5);
	for (long i = 0; i < message->player_count; i++)
	{
		bitstream_read_buffer(stream, &message->players[i], 96);
		message->player_indices[i] = bitstream_read_number(stream, 8) - 1;
		message->player_values[i] = bitstream_read_number(stream, 31) - 1;
	}
	message->has_secure_address = stream_read_bit(stream);
	if (message->has_secure_address)
		bitstream_read_buffer(stream, &message->secure_address, 32);
	message->join_type = bitstream_read_number(stream, 2);
	if (message->join_type == 2)
	{
		message->average_level = bitstream_read_number(stream, 7);
		message->maximum_level = bitstream_read_number(stream, 7);
		message->minimum_level = bitstream_read_number(stream, 7);
		bitstream_read_buffer(stream, &message->address0, 32);
		bitstream_read_buffer(stream, &message->address1, 32);
		bitstream_read_buffer(stream, &message->address3, 32);
		bitstream_read_buffer(stream, &message->address2, 32);
		if (stream_read_bit(stream))
			bitstream_read_buffer(stream, &message->xnaddr, 96);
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
	bitstream_write_buffer(stream, &message->nonce, 64);
	bitstream_write_buffer(stream, &message->nonce2, 64);
}

// @retail 0x000ad1e0
bool __stdcall message_join_abort_decode(s_bitstream *stream, long size, s_message_join_abort *message)
{
	bitstream_read_buffer(stream, &message->nonce, 64);
	bitstream_read_buffer(stream, &message->nonce2, 64);
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// The host uses reason 2 for privacy, 3 for an unavailable host and 4 for lack of space.
// @retail 0x000ad230
void __stdcall message_join_refuse_encode(s_bitstream *stream, long size, s_message_join_refuse *message)
{
	bitstream_write_buffer(stream, &message->nonce, 64);
	stream_write_checked(stream, message->reason, 4);
}

// @retail 0x000ad290
bool __stdcall message_join_refuse_decode(s_bitstream *stream, long size, s_message_join_refuse *message)
{
	bitstream_read_buffer(stream, &message->nonce, 64);
	message->reason = bitstream_read_number(stream, 4);
	return stream_overflowed(stream) ? false : true;
}

// @retail 0xad2e0
bool __stdcall leave_session_decode(s_bitstream *stream, long unknown, s_session_id_message *message)
{
	bitstream_read_buffer(stream, message->session_id, 0x40);
	bool result = !stream_overflowed(stream);
	return result;
}

// @retail 0xad320
void __stdcall handoff_encode(s_bitstream *stream, long unknown, s_handoff_message const *message)
{
	bitstream_write_buffer(stream, message, 0x40);
	stream_write_checked(stream, message->peer_count, 4);
	bitstream_write_buffer(stream, message->address, 0x120);
}

// @retail 0xad390
bool __stdcall handoff_decode(s_bitstream *stream, long unknown, s_handoff_message *message)
{
	bitstream_read_buffer(stream, message->session_id, 0x40);
	message->peer_count = (short)bitstream_read_number(stream, 4);
	bitstream_read_buffer(stream, message->address, 0x120);
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// @retail 0xad3f0
bool __stdcall session_disband_decode(s_bitstream *stream, long unknown, s_session_id_message *message)
{
	bitstream_read_buffer(stream, message->session_id, 0x40);
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// @retail 0xad430
void __stdcall host_decline_encode(s_bitstream *stream, long unknown, s_host_decline_message const *message)
{
	bitstream_write_buffer(stream, message, 0x40);
	stream_write_bit(stream, message->has_reason);
	if (message->has_reason)
	{
		stream_write_bit(stream, message->has_address_flag);
		stream_write_bit(stream, message->has_address);
		if (message->has_address)
			bitstream_write_buffer(stream, message->address, 0x120);
	}
}

// @retail 0xad530
bool __stdcall host_decline_decode(s_bitstream *stream, long unknown, s_host_decline_message *message)
{
	bitstream_read_buffer(stream, message->session_id, 0x40);
	message->has_reason = bitstream_read_flag(stream);
	if (message->has_reason)
	{
		message->has_address_flag = bitstream_read_flag(stream);
		message->has_address = bitstream_read_flag(stream);
		if (message->has_address)
			bitstream_read_buffer(stream, message->address, 0x120);
	}
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// @retail 0xad5a0
void __stdcall leave_session_encode(s_bitstream *stream, long unknown, s_session_id_message const *message)
{
	bitstream_write_buffer(stream, message, 0x40);
}

// @retail 0xad5c0
void __stdcall election_encode(s_bitstream *stream, long unknown, s_election_message const *message)
{
	bitstream_write_buffer(stream, message, 0x40);
	bitstream_write_buffer(stream, message->address0, 0x120);
	bitstream_write_buffer(stream, message->address1, 0x120);
	bitstream_write_number(stream, message->membership_version, 0x20);
	stream_write_checked(stream, message->host_member_index, 4);
	bitstream_write_buffer(stream, message->address2, 0x20);
	stream_write_checked(stream, message->peer_count, 5);
	for (long index = 0; index < message->peer_count; index++)
		bitstream_write_buffer(stream, message->peers[index], 0x30);
	stream_write_checked(stream, message->mask0, 16);
	stream_write_checked(stream, message->mask1, 16);
}

// A proposal can list up to 16 machines. Both masks must refer only to machines in that list.
// @retail 0xad710
bool __stdcall election_decode(s_bitstream *stream, long unknown, s_election_message *message)
{
	bool valid = true;
	bitstream_read_buffer(stream, message->session_id, 0x40);
	bitstream_read_buffer(stream, message->address0, 0x120);
	bitstream_read_buffer(stream, message->address1, 0x120);
	message->membership_version = bitstream_read_number(stream, 0x20);
	message->host_member_index = bitstream_read_number(stream, 4);
	bitstream_read_buffer(stream, message->address2, 0x20);
	message->peer_count = bitstream_read_number(stream, 5);
	if (message->peer_count >= 0 && (dword)message->peer_count <= 0x10)
	{
		for (long index = 0; index < message->peer_count; index++)
			bitstream_read_buffer(stream, message->peers[index], 0x30);
	}
	else
		valid = false;
	message->mask0 = bitstream_read_number(stream, 0x10);
	message->mask1 = bitstream_read_number(stream, 0x10);
	if (valid && !stream_overflowed(stream))
	{
		if (mask_fits(message->mask0, message->peer_count) && mask_fits(message->mask1, message->peer_count))
			return true;
	}
	return false;
}

// @retail 0xad820
void __stdcall election_refuse_encode(s_bitstream *stream, long unknown, s_election_refuse_message const *message)
{
	bitstream_write_buffer(stream, message, 0x40);
	stream_write_checked(stream, message->reason, 4);
	stream_write_bit(stream, message->has_address);
	if (message->has_address)
		bitstream_write_buffer(stream, message->address, 0x120);
}

// Only reasons 1 through 10 are valid. A refusal can also identify the host the sender recognizes.
// @retail 0xad8d0
bool __stdcall election_refuse_decode(s_bitstream *stream, long unknown, s_election_refuse_message *message)
{
	bitstream_read_buffer(stream, message->session_id, 0x40);
	message->reason = bitstream_read_number(stream, 4);
	message->has_address = bitstream_read_flag(stream);
	if (message->has_address)
		bitstream_read_buffer(stream, message->address, 0x120);
	if (!stream_overflowed(stream) && message->reason > 0 && message->reason < 11)
		return true;
	return false;
}

// The peer sends its local time in a request of type 0. The host echoes it in a reply of type 1
// with its receive and send times on the session clock. All times are in milliseconds.
// @retail 0xad940
void __stdcall time_synchronize_encode(s_bitstream *stream, long unknown, s_time_synchronize_message const *message)
{
	bitstream_write_buffer(stream, message, 0x40);
	stream_write_checked(stream, message->type, 1);
	switch (message->type)
	{
	case 0:
	{
		dword time = GetTickCount();
		bitstream_write_number(stream, time, 0x20);
		return;
	}
	case 1:
	{
		dword time = network_session_time_since_start((const s_session_id *)message);
		bitstream_write_number(stream, message->peer_send_time, 0x20);
		bitstream_write_number(stream, message->host_receive_time, 0x20);
		bitstream_write_number(stream, time, 0x20);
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
bool __stdcall time_synchronize_decode(s_bitstream *stream, long unknown, s_time_synchronize_message *message)
{
	bitstream_read_buffer(stream, message->session_id, 0x40);
	message->type = (word)bitstream_read_number(stream, 1);
	bool result = !stream_overflowed(stream) && message->type < 2;
	if (result)
	{
		switch (message->type)
		{
		case 0:
			message->peer_send_time = bitstream_read_number(stream, 0x20);
			message->peer_receive_time = NONE;
			message->host_receive_time = network_session_time_since_start((const s_session_id *)message);
			message->host_send_time = NONE;
			break;
		case 1:
			message->peer_send_time = bitstream_read_number(stream, 0x20);
			message->peer_receive_time = GetTickCount();
			message->host_receive_time = bitstream_read_number(stream, 0x20);
			message->host_send_time = bitstream_read_number(stream, 0x20);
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
	memset(&message->peer_send_time, 0xff, 8);
	memset(&message->host_receive_time, 0xff, 8);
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
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_join_request, "join-request", 0x1b8, message_join_request_encode, message_join_request_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_join_abort, "join-abort", 0x10, message_join_abort_encode, message_join_abort_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_join_refuse, "join-refuse", 0xc, message_join_refuse_encode, message_join_refuse_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_leave_session, "leave-session", 8, leave_session_encode, leave_session_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_leave_acknowledge, "leave-acknowledge", 8, leave_acknowledge_encode, leave_acknowledge_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_session_disband, "session-disband", 8, session_disband_encode, session_disband_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_session_boot, "session-boot", 8, session_boot_encode, session_boot_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_handoff, "host-handoff", 0x2e, handoff_encode, handoff_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_peer_handoff, "peer-handoff", 0x2e, handoff_encode, handoff_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_transition, "host-transition", 8, host_transition_encode, host_transition_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_reestablish, "host-reestablish", 8, host_reestablish_encode, host_reestablish_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_decline, "host-decline", 0x30, host_decline_encode, host_decline_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_peer_reestablish, "peer-reestablish", 8, peer_reestablish_encode, peer_reestablish_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_peer_establish, "peer-establish", 8, peer_establish_encode, peer_establish_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_election, "election", 0xc8, election_encode, election_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_election_refuse, "election-refuse", 0x34, election_refuse_encode, election_refuse_decode);
	collection->network_message_set_definition(_network_message_type_time_synchronize, "time-synchronize", 0, 0x1c, 0x1c,
		(t_message_encode)time_synchronize_encode, (t_message_decode)time_synchronize_decode, (t_message_compare)time_synchronize_clear);
}
