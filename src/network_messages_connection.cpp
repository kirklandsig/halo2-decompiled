// @flags /O2 /Gr
/* These messages let machines ping one another, find System Link games and open or close
   connections. Each family registers the sizes of its records and the routines that pack
   and unpack them. */

#include "base_definitions.h"
#include "bitstream.h"
#include "network_message_types.h"

struct s_message_ping
{
	word id;
	byte unknown02[2];
	long timestamp;
	bool flag;
};

struct s_message_pong
{
	word id;
	byte unknown02[2];
	long timestamp;
	long state;
};

struct s_message_broadcast_search
{
	word id;
	byte unknown02[2];
	byte nonce[8];
};

struct s_message_broadcast_reply
{
	word id;
	byte unknown02[2];
	byte nonce[8];
	byte session[0x714];
};

struct s_message_connect_request
{
	dword identifier;
	long channel;
};

struct s_message_connect_refuse
{
	dword identifier;
	long reason;
};

struct s_message_connect_establish
{
	dword identifier;
	dword remote_identifier;
};

struct s_message_connect_closed
{
	dword identifier;
	dword remote_identifier;
	long reason;
};

// @retail 0x000ac490
void __stdcall message_ping_encode(s_bitstream *stream, long size, s_message_ping *message)
{
	stream_write_checked(stream, message->id, 16);
	bitstream_write_number(stream, message->timestamp, 32);
	stream_write_bit(stream, message->flag);
}

// @retail 0x000ac530
bool __stdcall message_ping_decode(s_bitstream *stream, long size, s_message_ping *message)
{
	message->id = (word)bitstream_read_number(stream, 16);
	message->timestamp = bitstream_read_number(stream, 32);
	message->flag = bitstream_read_flag(stream);
	return stream_overflowed(stream) ? false : true;
}

// A pong echoes the ping's identifier and timestamp and replaces its flag with a two-bit state.
// @retail 0x000ac580
void __stdcall message_pong_encode(s_bitstream *stream, long size, s_message_pong *message)
{
	stream_write_checked(stream, message->id, 16);
	bitstream_write_number(stream, message->timestamp, 32);
	stream_write_checked(stream, message->state, 2);
}

// @retail 0x000ac610
bool __stdcall message_pong_decode(s_bitstream *stream, long size, s_message_pong *message)
{
	message->id = (word)bitstream_read_number(stream, 16);
	message->timestamp = bitstream_read_number(stream, 32);
	message->state = bitstream_read_number(stream, 2);
	if (stream_overflowed(stream) || message->state < 0 || message->state >= 3)
		return false;
	return true;
}

// @retail 0x000ac670
void __stdcall message_broadcast_search_encode(s_bitstream *stream, long size, s_message_broadcast_search *message)
{
	stream_write_checked(stream, message->id, 16);
	bitstream_write_buffer(stream, &message->nonce, 64);
}

// @retail 0x000ac6e0
bool __stdcall message_broadcast_search_decode(s_bitstream *stream, long size, s_message_broadcast_search *message)
{
	message->id = (word)bitstream_read_number(stream, 16);
	bitstream_read_buffer(stream, &message->nonce, 64);
	return stream_overflowed(stream) ? false : true;
}

// The reply echoes the search nonce so the browser can match the session to its current search.
// @retail 0x000ac730
void __stdcall message_broadcast_reply_encode(s_bitstream *stream, long size, s_message_broadcast_reply *message)
{
	stream_write_checked(stream, message->id, 16);
	bitstream_write_buffer(stream, &message->nonce, 64);
	session_description_encode(stream, &message->session);
}

// @retail 0x000ac7a0
bool __stdcall message_broadcast_reply_decode(s_bitstream *stream, long size, s_message_broadcast_reply *message)
{
	message->id = (word)bitstream_read_number(stream, 16);
	bitstream_read_buffer(stream, &message->nonce, 64);
	if (session_description_decode(stream, &message->session) && !stream_overflowed(stream))
		return true;
	return false;
}

// @retail 0x000ac800
void network_message_types_register_discovery(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_ping, "ping", sizeof(s_message_ping), message_ping_encode, message_ping_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_pong, "pong", sizeof(s_message_pong), message_pong_encode, message_pong_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_broadcast_search, "broadcast-search", sizeof(s_message_broadcast_search), message_broadcast_search_encode, message_broadcast_search_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_broadcast_reply, "broadcast-reply", sizeof(s_message_broadcast_reply), message_broadcast_reply_encode, message_broadcast_reply_decode);
}

// The channel field carries the connection flags. The observer swaps bits 0 and 1
// when it reads them from the other end of the connection.
// @retail 0x000ac8a0
void __stdcall message_connect_request_encode(s_bitstream *stream, long size, s_message_connect_request *message)
{
	bitstream_write_number(stream, message->identifier, 32);
	stream_write_checked(stream, message->channel, 8);
}

// @retail 0x000ac900
bool __stdcall message_connect_request_decode(s_bitstream *stream, long size, s_message_connect_request *message)
{
	message->identifier = bitstream_read_number(stream, 32);
	message->channel = bitstream_read_number(stream, 8);
	return stream_overflowed(stream) ? false : true;
}

// @retail 0x000ac940
void __stdcall message_connect_refuse_encode(s_bitstream *stream, long size, s_message_connect_refuse *message)
{
	bitstream_write_number(stream, message->identifier, 32);
	stream_write_checked(stream, message->reason, 3);
}

// @retail 0x000ac9a0
bool __stdcall message_connect_refuse_decode(s_bitstream *stream, long size, s_message_connect_refuse *message)
{
	message->identifier = bitstream_read_number(stream, 32);
	message->reason = bitstream_read_number(stream, 3);
	return stream_overflowed(stream) ? false : true;
}

// The first identifier echoes the requester's sequence number. The second supplies the responder's.
// @retail 0x000ac9e0
void __stdcall message_connect_establish_encode(s_bitstream *stream, long size, s_message_connect_establish *message)
{
	bitstream_write_number(stream, message->identifier, 32);
	bitstream_write_number(stream, message->remote_identifier, 32);
}

// @retail 0x000aca00
bool __stdcall message_connect_establish_decode(s_bitstream *stream, long size, s_message_connect_establish *message)
{
	message->identifier = bitstream_read_number(stream, 32);
	message->remote_identifier = bitstream_read_number(stream, 32);
	return stream_overflowed(stream) ? false : true;
}

// @retail 0x000aca40
void __stdcall message_connect_closed_encode(s_bitstream *stream, long size, s_message_connect_closed *message)
{
	bitstream_write_number(stream, message->identifier, 32);
	bitstream_write_number(stream, message->remote_identifier, 32);
	stream_write_checked(stream, message->reason, 5);
}

// The five-bit field allows more values than the 18 reasons the game accepts for closing a connection.
// @retail 0x000acab0
bool __stdcall message_connect_closed_decode(s_bitstream *stream, long size, s_message_connect_closed *message)
{
	message->identifier = bitstream_read_number(stream, 32);
	message->remote_identifier = bitstream_read_number(stream, 32);
	message->reason = bitstream_read_number(stream, 5);
	if (stream_overflowed(stream) || message->reason < 0 || message->reason >= 18)
		return false;
	return true;
}

// @retail 0x000acb10
void network_message_types_register_connection(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_connect_request, "connect-request", sizeof(s_message_connect_request), message_connect_request_encode, message_connect_request_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_connect_refuse, "connect-refuse", sizeof(s_message_connect_refuse), message_connect_refuse_encode, message_connect_refuse_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_connect_establish, "connect-establish", sizeof(s_message_connect_establish), message_connect_establish_encode, message_connect_establish_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_connect_closed, "connect-closed", sizeof(s_message_connect_closed), message_connect_closed_encode, message_connect_closed_decode);
}
