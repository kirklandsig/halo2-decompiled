// @flags /O2 /Ob1 /arch:SSE /Gr
/* The message gateway, which carries messages outside of any connection. The messages for one address
   collect in a bit stream until the gateway sends them through the link as one out-of-band packet, and a
   packet that arrives is taken apart into its messages again. In a packet a 1 bit stands before each
   message and a 0 bit after the last. */

#include "base_definitions.h"
#include "bitstream.h"
#include "network_address_checks.h"
#include "link_endpoints_and_routes.h"
#include <string.h>
#include "network_message_types.h"

class c_session_message_dispatcher
{
public:
	void dispatch_message_from_address(const s_network_address_and_port *address, long message_type, const void *message);
};

#ifndef MIN
#define MIN(a,b) ((a)>(b)?(b):(a))
#endif

struct s_network_message_gateway
{
	virtual bool read_packet(const s_network_address_and_port *address, s_bitstream *stream);
	byte unknown04[4];
	c_packet_link *link;
	c_network_message_type_table *codec_table;
	c_session_message_dispatcher *handler;
	bool outgoing_packet_pending;
	byte outgoing_packet_storage[0x603];
	s_network_address_and_port outgoing_packet_address;
	s_bitstream outgoing_packet;
};

/* Ends a written stream and sets its size in bytes, rounded up to the stream's alignment. */
static inline void stream_finish_writing(s_bitstream *stream)
{
	long size_in_bytes = (stream->bit_position + 7) / 8;
	stream->size_in_bytes = size_in_bytes;
	long remainder = size_in_bytes % stream->byte_alignment;
	if (remainder != 0)
		stream->size_in_bytes = stream->byte_alignment - remainder + size_in_bytes;
	stream->mode = 2;
}

// @retail 0x7b330
void network_message_gateway_send_pending_messages(s_network_message_gateway *gateway)
{
	if (gateway->outgoing_packet_pending)
	{
		stream_write_bit(&gateway->outgoing_packet, false);
		stream_finish_writing(&gateway->outgoing_packet);
		network_link_send_out_of_band(gateway->link, &gateway->outgoing_packet, &gateway->outgoing_packet_address, NULL);
		gateway->outgoing_packet_pending = false;
	}
}

// network_observer_channel_forget_address flushes pending messages before dropping the address.
// Both this check and the queue compare only the address bytes and their length, ignoring the port.
// @retail 0x7b390
void network_message_gateway_send_pending_messages_to_address(s_network_message_gateway *gateway, s_network_address_and_port const *address)
{
	if (gateway->outgoing_packet_pending)
	{
		s_network_address_and_port const *a = &gateway->outgoing_packet_address;
		short length = MIN(a->address_length, address->address_length);
		if (a->address_length > 0 && a->address_length == address->address_length && memcmp(a, address, length) == 0)
			network_message_gateway_send_pending_messages(gateway);
	}
}

bool network_message_read_header(s_bitstream *stream, long *type, c_network_message_type_table const *collection, long *size);
void network_message_write_header(s_bitstream *stream, long type, long size);

/* Starts writing a stream. The tests of the mode always find 1 here; they are written this way to match the
   original's code. A stream that is read (mode 3 or 4) fails when it starts with 'debg'. */
static __forceinline void gateway_stream_begin(s_bitstream *stream)
{
	stream->byte_alignment = 1;
	stream->mode = 1;
	memset(stream->data, 0, stream->size_in_bytes);
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	if (stream->mode == 1)
	{
		stream->discarded_bit_count = 0;
		stream->rollback_count = 0;
	}
	else if (stream->mode == 3 || stream->mode == 4)
	{
		if (bitstream_read_number(stream, 32) == 'debg')
			stream->error = true;
		else
		{
			stream->bit_position = 0;
			stream->error = false;
		}
	}
}

// object is the gateway and destination points to the address. A change of address sends the old packet.
// If the message leaves no room for the final zero bit, undo it, send any earlier messages and retry.
// Failure in a fresh 0x518-byte packet returns false and leaves that empty packet pending.
// @retail 0x7b140
bool __stdcall network_message_of_band_queue(void *object, long destination, long type, long size, void *message)
{
	s_network_message_gateway *gateway = (s_network_message_gateway *)object;
	const s_network_address_and_port *address = (const s_network_address_and_port *)destination;
	bool result = false;
	if (gateway->outgoing_packet_pending)
	{
		const s_network_address_and_port *old = &gateway->outgoing_packet_address;
		short length = MIN(old->address_length, address->address_length);
		if (!(old->address_length > 0 && old->address_length == address->address_length &&
			memcmp(old, address, length) == 0))
			network_message_gateway_send_pending_messages(gateway);
	}
	for (;;)
	{
		bool started = false;
		if (!gateway->outgoing_packet_pending)
		{
			stream_set_buffer(&gateway->outgoing_packet, gateway->outgoing_packet_storage, 0x518);
			gateway_stream_begin(&gateway->outgoing_packet);
			gateway->outgoing_packet_address = *address;
			gateway->outgoing_packet_pending = true;
			started = true;
		}
		stream_save_position(&gateway->outgoing_packet);
		stream_write_bit(&gateway->outgoing_packet, true);
		c_network_message_type_table *collection = gateway->codec_table;
		network_message_write_header(&gateway->outgoing_packet, type, size);
		collection->m_types[type].encode(&gateway->outgoing_packet, size, message);
		s_bitstream *stream = &gateway->outgoing_packet;
		if (stream->bit_position + 1 <= stream->size_in_bytes << 3)
		{
			stream->checkpoint_count--;
			result = true;
			break;
		}
		if (started)
		{
			stream->bitstream_pop_saved_position(true);
			break;
		}
		stream->bitstream_pop_saved_position(true);
		network_message_gateway_send_pending_messages(gateway);
	}
	return result;
}

// Passes each message of a received packet to the dispatcher, if there is one. Returns false when the
// packet starts with 'debg' or holds a message that cannot be decoded; the messages before that one have
// been passed on by then.
// @retail 0x7afd0
bool s_network_message_gateway::read_packet(const s_network_address_and_port *address, s_bitstream *stream)
{
	bool result = true;
	unsigned __int64 storage[8192];
	stream->mode = 3;
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	if (bitstream_read_number(stream, 32) == 'debg')
		stream->error = true;
	else
	{
		stream->bit_position = 0;
		stream->error = false;
	}
	if (!stream_overflowed(stream))
	{
		while (stream_read_bit(stream))
		{
			long type = NONE;
			long size = 0;
			c_network_message_type_table *collection = codec_table;
			bool decoded = false;
			if (network_message_read_header(stream, &type, collection, &size))
			{
				memset(storage, 0, size);
				decoded = collection->m_types[type].decode(stream, size, storage);
			}
			result = decoded;
			if (!result)
				break;
			if (handler)
				handler->dispatch_message_from_address(address, type, storage);
		}
		if (result)
			stream->mode = 5;
	}
	else
		result = false;
	return result;
}
