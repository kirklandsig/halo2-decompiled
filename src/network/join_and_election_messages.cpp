// @flags /O2 /Gr
/* These messages let players join and leave a session, agree on a new host and synchronize clocks.
   The message table pairs each message type with two functions. An ..._encode function writes
   the message to a bit stream. An ..._decode function reads it back and returns true if the
   message passes its checks. The clock decoder checks for overflow after reading the message type
   but does not check again after reading the timestamps.
   Start at network_message_types_register_join_and_host, at the end. */

#include "base_definitions.h"
#include "bitstream.h"
#include "globals.h"
#include "network_message_types.h"
#include "network_session_messages.h"
#include "port_differences.h"
#include <string.h>
#include <xtl.h>

/* The functions of a message that carries just a session ID. SESSION_ID_ENCODE writes the ID to the stream.
   In the original, these encoders share the code of leave_session_encode.
   LEAVE_DECODE and SESSION_CONTROL_DECODE read it back and return true if it fits in the stream. The two spell
   the test differently because the original has two copies of the decoder, the code of leave_session_decode and that
   of session_disband_decode. */
#define SESSION_ID_ENCODE(name) \
	void __stdcall name##_encode(s_bitstream *stream, long size, s_session_id const *message) \
	{ \
		bitstream_write_buffer(stream, message, k_session_id_bits); \
	}

#define LEAVE_DECODE(name) \
	bool __stdcall name##_decode(s_bitstream *stream, long size, s_session_id *message) \
	{ \
		bitstream_read_buffer(stream, message, k_session_id_bits); \
		bool result = !stream_overflowed(stream); \
		return result; \
	}

#define SESSION_CONTROL_DECODE(name) \
	bool __stdcall name##_decode(s_bitstream *stream, long size, s_session_id *message) \
	{ \
		bitstream_read_buffer(stream, message, k_session_id_bits); \
		if (!stream_overflowed(stream)) \
			return true; \
		return false; \
	}

// Returns whether the mask has bits only for the first count machines.
static inline bool mask_fits(dword mask, dword count)
{
	return count >= k_long_bits || (mask >> count) == 0;
}

// Packs a request to join a session, including the players and any reservation timeout.
// Each player has a level and a rating in the hopper, the matchmaking playlist. Adding one to both
// lets zero stand for NONE in the message.
// Matchmaking also sends the average, highest and lowest level of the party, its host's bandwidth, the
// round-trip time, the search duration and an optional group ID.
// @retail 0x000acc20
void __stdcall message_join_request_encode(s_bitstream *stream, long size, s_network_message_joining_request *message)
{
	stream_write_checked(stream, message->version, k_message_identifier_bits);
	bitstream_write_buffer(stream, &message->session_id, k_session_id_bits);
	bitstream_write_buffer(stream, &message->request.nonce, sizeof(message->request.nonce) * k_stream_bits_per_byte);
	bitstream_write_buffer(stream, &message->request.party_session_id, k_session_id_bits);
	bitstream_write_buffer(stream, &message->request.member_identity, k_member_identity_bits);
	stream_write_checked(stream, message->request.player_count, k_session_count_bits);
	for (long i = 0; i < message->request.player_count; i++)
	{
		bitstream_write_buffer(stream, &message->request.player_identities[i], k_user_id_bits);
		stream_write_checked(stream, message->request.hopper_levels[i] + 1, k_join_level_bits);
		stream_write_checked(stream, message->request.hopper_ratings[i] + 1, k_join_rating_bits);
	}
	stream_write_bit(stream, message->request.reserves_places);
	if (message->request.reserves_places)
		bitstream_write_buffer(stream, &message->request.reservation_timeout, k_long_bits);
	stream_write_checked(stream, message->request.details.join_type, k_join_type_bits);
	if (message->request.details.join_type == _join_type_matchmaking)
	{
		stream_write_checked(stream, message->request.details.average_level, k_hopper_level_bits);
		stream_write_checked(stream, message->request.details.maximum_level, k_hopper_level_bits);
		stream_write_checked(stream, message->request.details.minimum_level, k_hopper_level_bits);
		bitstream_write_buffer(stream, &message->request.details.host_downstream_bandwidth, k_long_bits);
		bitstream_write_buffer(stream, &message->request.details.host_upstream_bandwidth, k_long_bits);
		bitstream_write_buffer(stream, &message->request.details.median_round_trip_time, k_long_bits);
		bitstream_write_buffer(stream, &message->request.details.search_time, k_long_bits);
		bool has_clan = memcmp(&message->request.details.common_clan_id, g_network_empty_identifier,
			sizeof(message->request.details.common_clan_id)) != 0;
		stream_write_bit(stream, has_clan);
		if (has_clan)
			bitstream_write_buffer(stream, &message->request.details.common_clan_id, k_user_id_bits);
	}
}

// Unpacks a join request and returns true if the stream does not overflow and the player count passes its checks.
// Both builds reject a negative count. Only the PC version checks that the players fit in the arrays before reading them.
// A matchmaking request without a common group clears the group ID. Other join types leave it untouched.
// @retail 0x000acfa0
bool __stdcall message_join_request_decode(s_bitstream *stream, long size, s_network_message_joining_request *message)
{
	message->version = (word)bitstream_read_number(stream, k_message_identifier_bits);
	bitstream_read_buffer(stream, &message->session_id, k_session_id_bits);
	bitstream_read_buffer(stream, &message->request.nonce, sizeof(message->request.nonce) * k_stream_bits_per_byte);
	bitstream_read_buffer(stream, &message->request.party_session_id, k_session_id_bits);
	bitstream_read_buffer(stream, &message->request.member_identity, k_member_identity_bits);
	message->request.player_count = bitstream_read_number(stream, k_session_count_bits);
	PORT_RETURN_IF(message->request.player_count > MAXIMUM_PLAYERS_PER_SESSION, false); // the count can say 31
	for (long i = 0; i < message->request.player_count; i++)
	{
		bitstream_read_buffer(stream, &message->request.player_identities[i], k_user_id_bits);
		message->request.hopper_levels[i] = bitstream_read_number(stream, k_join_level_bits) - 1;
		message->request.hopper_ratings[i] = bitstream_read_number(stream, k_join_rating_bits) - 1;
	}
	message->request.reserves_places = stream_read_bit(stream);
	if (message->request.reserves_places)
		bitstream_read_buffer(stream, &message->request.reservation_timeout, k_long_bits);
	message->request.details.join_type = bitstream_read_number(stream, k_join_type_bits);
	if (message->request.details.join_type == _join_type_matchmaking)
	{
		message->request.details.average_level = bitstream_read_number(stream, k_hopper_level_bits);
		message->request.details.maximum_level = bitstream_read_number(stream, k_hopper_level_bits);
		message->request.details.minimum_level = bitstream_read_number(stream, k_hopper_level_bits);
		bitstream_read_buffer(stream, &message->request.details.host_downstream_bandwidth, k_long_bits);
		bitstream_read_buffer(stream, &message->request.details.host_upstream_bandwidth, k_long_bits);
		bitstream_read_buffer(stream, &message->request.details.median_round_trip_time, k_long_bits);
		bitstream_read_buffer(stream, &message->request.details.search_time, k_long_bits);
		if (stream_read_bit(stream))
			bitstream_read_buffer(stream, &message->request.details.common_clan_id, k_user_id_bits);
		else
			memset(&message->request.details.common_clan_id, 0, sizeof(message->request.details.common_clan_id));
	}
	if (stream_overflowed(stream) || message->request.player_count < 0)
		return false;
	return true;
}

// Packs the cancellation of a join request. It repeats the nonce, a random number that the machine made
// for the request.
// @retail 0x000ad1c0
void __stdcall message_join_abort_encode(s_bitstream *stream, long size, s_network_message_join_abort *message)
{
	bitstream_write_buffer(stream, &message->session_id, k_session_id_bits);
	bitstream_write_buffer(stream, &message->nonce, sizeof(message->nonce) * k_stream_bits_per_byte);
}

// Unpacks a join cancellation and returns true if the session ID and nonce fit in the stream.
// @retail 0x000ad1e0
bool __stdcall message_join_abort_decode(s_bitstream *stream, long size, s_network_message_join_abort *message)
{
	bitstream_read_buffer(stream, &message->session_id, k_session_id_bits);
	bitstream_read_buffer(stream, &message->nonce, sizeof(message->nonce) * k_stream_bits_per_byte);
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// Packs the host's refusal of a join request, with an e_join_refusal as the reason. The host also answers
// a canceled join with this message. The reason then says whether the cancellation succeeded.
// @retail 0x000ad230
void __stdcall message_join_refuse_encode(s_bitstream *stream, long size, s_network_message_join_refusal *message)
{
	bitstream_write_buffer(stream, &message->session_id, k_session_id_bits);
	stream_write_checked(stream, message->reason, k_join_refusal_bits);
}

// Unpacks the host's refusal of a join request and returns true if both fields fit in the stream.
// The reason is not checked.
// @retail 0x000ad290
bool __stdcall message_join_refuse_decode(s_bitstream *stream, long size, s_network_message_join_refusal *message)
{
	bitstream_read_buffer(stream, &message->session_id, k_session_id_bits);
	message->reason = bitstream_read_number(stream, k_join_refusal_bits);
	return stream_overflowed(stream) ? false : true;
}

// Unpacks a request to leave the session and returns true if its only field, the session ID, fits in the stream.
// @retail 0xad2e0
bool __stdcall leave_session_decode(s_bitstream *stream, long size, s_session_id *message)
{
	bitstream_read_buffer(stream, message, k_session_id_bits);
	bool result = !stream_overflowed(stream);
	return result;
}

// Packs a handoff: the roster index and the identity of the machine that is to become the host.
// The outgoing host proposes it, and the machine confirms with the same fields.
// @retail 0xad320
void __stdcall handoff_encode(s_bitstream *stream, long size, s_network_message_handoff const *message)
{
	bitstream_write_buffer(stream, &message->session_id, k_session_id_bits);
	stream_write_checked(stream, message->member_index, k_session_index_bits);
	bitstream_write_buffer(stream, &message->identity, k_member_identity_bits);
}

// Unpacks the proposal or confirmation of a new host and returns true if all three fields fit in the stream.
// @retail 0xad390
bool __stdcall handoff_decode(s_bitstream *stream, long size, s_network_message_handoff *message)
{
	bitstream_read_buffer(stream, &message->session_id, k_session_id_bits);
	message->member_index = (short)bitstream_read_number(stream, k_session_index_bits);
	bitstream_read_buffer(stream, &message->identity, k_member_identity_bits);
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// Unpacks a notice that the session is disbanded and returns true if its only field, the session ID, fits in the
// stream.
// @retail 0xad3f0
bool __stdcall session_disband_decode(s_bitstream *stream, long size, s_session_id *message)
{
	bitstream_read_buffer(stream, message, k_session_id_bits);
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// Packs the answer of a machine that declines to act as the host. An outgoing host also sends it to name
// its successor. If has_details is set, the message also says whether the machine knows the sender and, if
// has_identity is set, which host the machine follows or who succeeds it. Otherwise it ends after that flag.
// @retail 0xad430
void __stdcall host_decline_encode(s_bitstream *stream, long size, s_network_message_host_decline const *message)
{
	bitstream_write_buffer(stream, &message->session_id, k_session_id_bits);
	stream_write_bit(stream, message->has_details);
	if (message->has_details)
	{
		stream_write_bit(stream, message->recognizes_sender);
		stream_write_bit(stream, message->has_identity);
		if (message->has_identity)
			bitstream_write_buffer(stream, &message->identity, k_member_identity_bits);
	}
}

// Unpacks a machine's refusal to act as host and returns true if all fields sent fit in the stream.
// Fields that were not sent stay untouched.
// @retail 0xad530
bool __stdcall host_decline_decode(s_bitstream *stream, long size, s_network_message_host_decline *message)
{
	bitstream_read_buffer(stream, &message->session_id, k_session_id_bits);
	message->has_details = bitstream_read_flag(stream);
	if (message->has_details)
	{
		message->recognizes_sender = bitstream_read_flag(stream);
		message->has_identity = bitstream_read_flag(stream);
		if (message->has_identity)
			bitstream_read_buffer(stream, &message->identity, k_member_identity_bits);
	}
	if (!stream_overflowed(stream))
		return true;
	return false;
}

// Packs a request to leave the session, which carries just the session ID.
// @retail 0xad5a0
void __stdcall leave_session_encode(s_bitstream *stream, long size, s_session_id const *message)
{
	bitstream_write_buffer(stream, message, k_session_id_bits);
}

// Packs a machine's choice of a new host after the old one is lost, with the machines it knows.
// One mask marks those that the proposed host can reach, the other those that agree on it.
// @retail 0xad5c0
void __stdcall election_encode(s_bitstream *stream, long size, s_network_message_election const *message)
{
	bitstream_write_buffer(stream, &message->session_id, k_session_id_bits);
	bitstream_write_buffer(stream, &message->map.previous_host, k_member_identity_bits);
	bitstream_write_buffer(stream, &message->map.proposed_host, k_member_identity_bits);
	bitstream_write_number(stream, message->map.membership_version, k_long_bits);
	stream_write_checked(stream, message->map.host_member_index, k_session_index_bits);
	bitstream_write_buffer(stream, &message->map.host_bandwidth_estimate, k_long_bits);
	stream_write_checked(stream, message->map.machine_count, k_session_count_bits);
	for (long index = 0; index < message->map.machine_count; index++)
		bitstream_write_buffer(stream, &message->map.machines[index], k_machine_address_bits);
	stream_write_checked(stream, message->map.reachable_mask, k_session_mask_bits);
	stream_write_checked(stream, message->map.agreement_mask, k_session_mask_bits);
}

// Unpacks a machine's choice of a new host and returns true if the message fits in the stream,
// the machine count is from 0 through 16 and both masks refer only to machines in the list.
// @retail 0xad710
bool __stdcall election_decode(s_bitstream *stream, long size, s_network_message_election *message)
{
	bool valid = true;
	bitstream_read_buffer(stream, &message->session_id, k_session_id_bits);
	bitstream_read_buffer(stream, &message->map.previous_host, k_member_identity_bits);
	bitstream_read_buffer(stream, &message->map.proposed_host, k_member_identity_bits);
	message->map.membership_version = bitstream_read_number(stream, k_long_bits);
	message->map.host_member_index = bitstream_read_number(stream, k_session_index_bits);
	bitstream_read_buffer(stream, &message->map.host_bandwidth_estimate, k_long_bits);
	message->map.machine_count = bitstream_read_number(stream, k_session_count_bits);
	if (message->map.machine_count >= 0 && (dword)message->map.machine_count <= MAXIMUM_PLAYERS_PER_SESSION)
	{
		for (long index = 0; index < message->map.machine_count; index++)
			bitstream_read_buffer(stream, &message->map.machines[index], k_machine_address_bits);
	}
	else
		valid = false;
	message->map.reachable_mask = bitstream_read_number(stream, k_session_mask_bits);
	message->map.agreement_mask = bitstream_read_number(stream, k_session_mask_bits);
	if (valid && !stream_overflowed(stream))
	{
		if (mask_fits(message->map.reachable_mask, message->map.machine_count) &&
			mask_fits(message->map.agreement_mask, message->map.machine_count))
			return true;
	}
	return false;
}

// Packs the refusal of a proposed host, with an e_election_refusal as the reason.
// @retail 0xad820
void __stdcall election_refuse_encode(s_bitstream *stream, long size, s_network_message_election_refuse const *message)
{
	bitstream_write_buffer(stream, &message->session_id, k_session_id_bits);
	stream_write_checked(stream, message->reason, k_election_refusal_bits);
	stream_write_bit(stream, message->has_identity);
	if (message->has_identity)
		bitstream_write_buffer(stream, &message->identity, k_member_identity_bits);
}

// Unpacks an election refusal and returns true if the message fits in the stream and its reason is valid.
// The refusal can also identify the host that the sender recognizes.
// @retail 0xad8d0
bool __stdcall election_refuse_decode(s_bitstream *stream, long size, s_network_message_election_refuse *message)
{
	bitstream_read_buffer(stream, &message->session_id, k_session_id_bits);
	message->reason = bitstream_read_number(stream, k_election_refusal_bits);
	message->has_identity = bitstream_read_flag(stream);
	if (message->has_identity)
		bitstream_read_buffer(stream, &message->identity, k_member_identity_bits);
	if (!stream_overflowed(stream) && message->reason > 0 && message->reason < k_election_refusal_end)
		return true;
	return false;
}

// Packs one half of a clock exchange. The peer sends its local time in a request. The host echoes it
// in a reply with its receive and send times on the session clock. All times are in milliseconds.
// @retail 0xad940
void __stdcall time_synchronize_encode(s_bitstream *stream, long size, s_network_message_time_synchronize const *message)
{
	bitstream_write_buffer(stream, &message->session_id, k_session_id_bits);
	stream_write_checked(stream, message->type, k_time_synchronize_bits);
	switch (message->type)
	{
	case _time_synchronize_request:
	{
		dword time = GetTickCount();
		bitstream_write_number(stream, time, k_long_bits);
		return;
	}
	case _time_synchronize_reply:
	{
		dword time = network_session_time_since_start(&message->session_id);
		bitstream_write_number(stream, message->times[_peer_send_time], k_long_bits);
		bitstream_write_number(stream, message->times[_host_receive_time], k_long_bits);
		bitstream_write_number(stream, time, k_long_bits);
		return;
	}
	default:
		__assume(0);
	}
}

// Unpacks one half of a clock exchange and returns true if the session ID and a valid message
// type fit in the stream. Adds the receiver's arrival time. The decoder does not check again
// for overflow after reading the timestamps. With all four timestamps the peer can estimate
// the clock offset from both directions of the exchange.
// @retail 0xad9e0
bool __stdcall time_synchronize_decode(s_bitstream *stream, long size, s_network_message_time_synchronize *message)
{
	bitstream_read_buffer(stream, &message->session_id, k_session_id_bits);
	message->type = (word)bitstream_read_number(stream, k_time_synchronize_bits);
	bool result = !stream_overflowed(stream) && message->type < k_time_synchronize_type_count;
	if (result)
	{
		switch (message->type)
		{
		case _time_synchronize_request:
			message->times[_peer_send_time] = bitstream_read_number(stream, k_long_bits);
			message->times[_peer_receive_time] = NONE;
			message->times[_host_receive_time] = network_session_time_since_start(&message->session_id);
			message->times[_host_send_time] = NONE;
			break;
		case _time_synchronize_reply:
			message->times[_peer_send_time] = bitstream_read_number(stream, k_long_bits);
			message->times[_peer_receive_time] = GetTickCount();
			message->times[_host_receive_time] = bitstream_read_number(stream, k_long_bits);
			message->times[_host_send_time] = bitstream_read_number(stream, k_long_bits);
			break;
		default:
			__assume(0);
		}
	}
	return result;
}

// Clears all four timestamps in the second message to NONE and returns true. The message table
// keeps it as the comparison callback of clock messages.
// @retail 0xada90
bool __stdcall time_synchronize_clear(long message_size, void *first, void *second)
{
	// Clearing the timestamps in two halves matches the original's code. A long of 0xff bytes is NONE.
	memset(((s_network_message_time_synchronize *)second)->times, 0xff,
		sizeof(((s_network_message_time_synchronize *)second)->times) / 2);
	memset(((s_network_message_time_synchronize *)second)->times + _host_receive_time, 0xff,
		sizeof(((s_network_message_time_synchronize *)second)->times) / 2);
	return true;
}

/* These messages carry just the session ID. Their type says the rest.
   leave_acknowledge: the host confirms that a machine leaves.
   session_disband: the host ends a pending join. An established peer treats the notice as loss of the host.
   session_boot: the host tells a member that it is booted.
   host_transition: the host orders its chosen successor to take over.
   host_reestablish: a machine announces that it is the host, after a change or in answer to an election.
   peer_reestablish: a peer confirms the host that announced itself.
   peer_establish: a peer announces itself to the host when their channel opens, or to the leader once it
   has joined. */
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

// Enters the messages of this file in the table of message types, each with its name, its size and
// its two functions. The sizes describe the records in memory. The number of bits sent depends on
// their fields.
// @retail 0xadab0
void network_message_types_register_join_and_host(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_join_request, "join-request", sizeof(s_network_message_joining_request),
		message_join_request_encode, message_join_request_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_join_abort, "join-abort", sizeof(s_network_message_join_abort),
		message_join_abort_encode, message_join_abort_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_join_refuse, "join-refuse", sizeof(s_network_message_join_refusal),
		message_join_refuse_encode, message_join_refuse_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_leave_session, "leave-session", sizeof(s_session_id),
		leave_session_encode, leave_session_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_leave_acknowledge, "leave-acknowledge", sizeof(s_session_id),
		leave_acknowledge_encode, leave_acknowledge_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_session_disband, "session-disband", sizeof(s_session_id),
		session_disband_encode, session_disband_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_session_boot, "session-boot", sizeof(s_session_id),
		session_boot_encode, session_boot_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_handoff, "host-handoff", sizeof(s_network_message_handoff),
		handoff_encode, handoff_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_peer_handoff, "peer-handoff", sizeof(s_network_message_handoff),
		handoff_encode, handoff_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_transition, "host-transition", sizeof(s_session_id),
		host_transition_encode, host_transition_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_reestablish, "host-reestablish", sizeof(s_session_id),
		host_reestablish_encode, host_reestablish_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_host_decline, "host-decline", sizeof(s_network_message_host_decline),
		host_decline_encode, host_decline_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_peer_reestablish, "peer-reestablish", sizeof(s_session_id),
		peer_reestablish_encode, peer_reestablish_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_peer_establish, "peer-establish", sizeof(s_session_id),
		peer_establish_encode, peer_establish_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_election, "election", sizeof(s_network_message_election),
		election_encode, election_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_election_refuse, "election-refuse",
		sizeof(s_network_message_election_refuse),
		election_refuse_encode, election_refuse_decode);
	collection->network_message_set_definition(_network_message_type_time_synchronize, "time-synchronize", 0,
		sizeof(s_network_message_time_synchronize), sizeof(s_network_message_time_synchronize),
		(t_message_encode)time_synchronize_encode, (t_message_decode)time_synchronize_decode,
		time_synchronize_clear);
}
