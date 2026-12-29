// @flags /O2 /Gr
/* These messages let machines answer pings, find System Link games and open or close
   connections. Each family registers the sizes of its records and the routines that pack
   and unpack them. */

#include "base_definitions.h"
#include "bitstream.h"
#include "network_message_types.h"
#include "network_connection_messages.h"
#include "link_connection.h"

// @retail 0x000ac490
void __stdcall message_ping_encode(s_bitstream *stream, long size, s_network_message_echo_request *message)
{
	stream_write_checked(stream, message->identifier, k_message_identifier_bits);
	bitstream_write_number(stream, message->timestamp, k_long_bits);
	stream_write_bit(stream, message->ignored_flag);
}

// @retail 0x000ac530
bool __stdcall message_ping_decode(s_bitstream *stream, long size, s_network_message_echo_request *message)
{
	message->identifier = (word)bitstream_read_number(stream, k_message_identifier_bits);
	message->timestamp = bitstream_read_number(stream, k_long_bits);
	message->ignored_flag = bitstream_read_flag(stream);
	return stream_overflowed(stream) ? false : true;
}

// Write the pong's identifier, timestamp and state. The sender copies the identifier and
// timestamp from the ping and sets the state to k_pong_state.
// @retail 0x000ac580
void __stdcall message_pong_encode(s_bitstream *stream, long size, s_network_message_echo_reply *message)
{
	stream_write_checked(stream, message->identifier, k_message_identifier_bits);
	bitstream_write_number(stream, message->timestamp, k_long_bits);
	stream_write_checked(stream, message->state, k_pong_state_bits);
}

// @retail 0x000ac610
bool __stdcall message_pong_decode(s_bitstream *stream, long size, s_network_message_echo_reply *message)
{
	message->identifier = (word)bitstream_read_number(stream, k_message_identifier_bits);
	message->timestamp = bitstream_read_number(stream, k_long_bits);
	message->state = bitstream_read_number(stream, k_pong_state_bits);
	if (stream_overflowed(stream) || message->state < 0 || message->state >= k_pong_state_count)
		return false;
	return true;
}

// @retail 0x000ac670
void __stdcall message_broadcast_search_encode(s_bitstream *stream, long size, s_network_message_session_query *message)
{
	stream_write_checked(stream, message->version, k_message_identifier_bits);
	bitstream_write_buffer(stream, &message->session_id, k_session_id_bits);
}

// @retail 0x000ac6e0
bool __stdcall message_broadcast_search_decode(s_bitstream *stream, long size, s_network_message_session_query *message)
{
	message->version = (word)bitstream_read_number(stream, k_message_identifier_bits);
	bitstream_read_buffer(stream, &message->session_id, k_session_id_bits);
	return stream_overflowed(stream) ? false : true;
}

// Write the host's search reply with the version, search ID and description of its session.
// search_id echoes the query's session_id. The ID of the game itself is in description.session_id.
// @retail 0x000ac730
void __stdcall message_broadcast_reply_encode(s_bitstream *stream, long size, s_network_message_search_reply *message)
{
	stream_write_checked(stream, message->version, k_message_identifier_bits);
	bitstream_write_buffer(stream, &message->search_id, k_session_id_bits);
	session_description_encode(stream, &message->description);
}

// @retail 0x000ac7a0
bool __stdcall message_broadcast_reply_decode(s_bitstream *stream, long size, s_network_message_search_reply *message)
{
	message->version = (word)bitstream_read_number(stream, k_message_identifier_bits);
	bitstream_read_buffer(stream, &message->search_id, k_session_id_bits);
	if (session_description_decode(stream, &message->description) && !stream_overflowed(stream))
		return true;
	return false;
}

// @retail 0x000ac800
void network_message_types_register_discovery(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_ping, "ping", sizeof(s_network_message_echo_request),
		message_ping_encode, message_ping_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_pong, "pong", sizeof(s_network_message_echo_reply),
		message_pong_encode, message_pong_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_broadcast_search, "broadcast-search",
		sizeof(s_network_message_session_query),
		message_broadcast_search_encode, message_broadcast_search_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_broadcast_reply, "broadcast-reply",
		sizeof(s_network_message_search_reply),
		message_broadcast_reply_encode, message_broadcast_reply_decode);
}

// Write the sender's sequence number and connection flags into the connection request.
// The observer swaps the near and far end flags because the sender's near end is the receiver's far end.
// @retail 0x000ac8a0
void __stdcall message_connect_request_encode(s_bitstream *stream, long size, s_network_message_connection_request *message)
{
	bitstream_write_number(stream, message->sequence, k_long_bits);
	stream_write_checked(stream, message->flags, k_connection_flag_bits);
}

// @retail 0x000ac900
bool __stdcall message_connect_request_decode(s_bitstream *stream, long size, s_network_message_connection_request *message)
{
	message->sequence = bitstream_read_number(stream, k_long_bits);
	message->flags = bitstream_read_number(stream, k_connection_flag_bits);
	return stream_overflowed(stream) ? false : true;
}

// @retail 0x000ac940
void __stdcall message_connect_refuse_encode(s_bitstream *stream, long size, s_network_message_connection_refusal *message)
{
	bitstream_write_number(stream, message->receiver_sequence, k_long_bits);
	stream_write_checked(stream, message->reason, k_connect_refusal_bits);
}

// @retail 0x000ac9a0
bool __stdcall message_connect_refuse_decode(s_bitstream *stream, long size, s_network_message_connection_refusal *message)
{
	message->receiver_sequence = bitstream_read_number(stream, k_long_bits);
	message->reason = bitstream_read_number(stream, k_connect_refusal_bits);
	return stream_overflowed(stream) ? false : true;
}

// Write the connection reply by echoing the requester's sequence number first and supplying the responder's second.
// @retail 0x000ac9e0
void __stdcall message_connect_establish_encode(s_bitstream *stream, long size, s_network_message_connection_established *message)
{
	bitstream_write_number(stream, message->receiver_sequence, k_long_bits);
	bitstream_write_number(stream, message->sender_sequence, k_long_bits);
}

// @retail 0x000aca00
bool __stdcall message_connect_establish_decode(s_bitstream *stream, long size, s_network_message_connection_established *message)
{
	message->receiver_sequence = bitstream_read_number(stream, k_long_bits);
	message->sender_sequence = bitstream_read_number(stream, k_long_bits);
	return stream_overflowed(stream) ? false : true;
}

// @retail 0x000aca40
void __stdcall message_connect_closed_encode(s_bitstream *stream, long size, s_network_message_connect_closed *message)
{
	bitstream_write_number(stream, message->receiver_sequence, k_long_bits);
	bitstream_write_number(stream, message->sender_sequence, k_long_bits);
	stream_write_checked(stream, message->reason, k_close_reason_bits);
}

// Read both sequence numbers and the close reason and return true if the stream has
// enough data and the game recognizes the reason.
// @retail 0x000acab0
bool __stdcall message_connect_closed_decode(s_bitstream *stream, long size, s_network_message_connect_closed *message)
{
	message->receiver_sequence = bitstream_read_number(stream, k_long_bits);
	message->sender_sequence = bitstream_read_number(stream, k_long_bits);
	message->reason = bitstream_read_number(stream, k_close_reason_bits);
	if (stream_overflowed(stream) || message->reason < 0 || message->reason >= k_link_connection_close_reason_count)
		return false;
	return true;
}

// @retail 0x000acb10
void network_message_types_register_connection(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_connect_request, "connect-request",
		sizeof(s_network_message_connection_request),
		message_connect_request_encode, message_connect_request_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_connect_refuse, "connect-refuse",
		sizeof(s_network_message_connection_refusal),
		message_connect_refuse_encode, message_connect_refuse_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_connect_establish, "connect-establish",
		sizeof(s_network_message_connection_established),
		message_connect_establish_encode, message_connect_establish_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_connect_closed, "connect-closed",
		sizeof(s_network_message_connect_closed),
		message_connect_closed_encode, message_connect_closed_decode);
}
