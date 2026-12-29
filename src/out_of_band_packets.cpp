// @flags /O2 /Ob1 /arch:SSE /Gr
/* The message gateway, which carries messages outside of any connection. The messages for one address
   collect in a bit stream until the gateway sends them through the link as one out-of-band packet, and a
   packet that arrives is taken apart into its messages again. In a packet a 1 bit stands before each
   message and a 0 bit after the last. */

#include "base_definitions.h"
#include "network_lifecycle.h"
#include "session_message_dispatch.h"
#include <string.h>
#include "out_of_band_packets.h"
#include "message_type_and_size.h"
#include "bitstream_vectors.h"
#include "value_limits.h"

enum
{
	k_gateway_byte_alignment = 1,
	// The size field in a message header is 16 bits.
	k_decoded_message_bytes = 1 << 16
};

/* Ends a written stream and sets its size in bytes, rounded up to the stream's alignment. */
static inline void stream_finish_writing(s_bitstream *stream)
{
	long size_in_bytes = (stream->bit_position + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
	stream->size_in_bytes = size_in_bytes;
	long remainder = size_in_bytes % stream->byte_alignment;
	if (remainder != 0)
		stream->size_in_bytes = stream->byte_alignment - remainder + size_in_bytes;
	stream->mode = _bitstream_mode_written;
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

// Sends the pending packet if it goes to this address. network_observer_channel_forget_address calls this
// before it drops the address. Two addresses are the same if they have the same length above zero and the
// same bytes. The port does not count, here or in network_message_out_of_band_queue.
// @retail 0x7b390
void network_message_gateway_send_pending_messages_to_address(s_network_message_gateway *gateway, s_network_address_and_port const *address)
{
	if (gateway->outgoing_packet_pending)
	{
		s_network_address_and_port const *pending = &gateway->outgoing_packet_address;
		short length = MIN(pending->address_length, address->address_length);
		if (pending->address_length > 0 && pending->address_length == address->address_length && memcmp(pending, address, length) == 0)
			network_message_gateway_send_pending_messages(gateway);
	}
}

/* Starts writing a stream. The original tests the mode it has just set. A stream that is read fails when it
   starts with 'debg'. */
static __forceinline void gateway_stream_begin(s_bitstream *stream)
{
	stream->byte_alignment = k_gateway_byte_alignment;
	stream->mode = _bitstream_mode_writing;
	memset(stream->data, 0, stream->size_in_bytes);
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	if (stream->mode == _bitstream_mode_writing)
	{
		stream->discarded_bit_count = 0;
		stream->rollback_count = 0;
	}
	else if (stream->mode == _bitstream_mode_reading || stream->mode == _bitstream_mode_skipping)
	{
		if (bitstream_read_number(stream, k_stream_dword_bits) == k_debug_marker)
			stream->error = true;
		else
		{
			stream->bit_position = 0;
			stream->error = false;
		}
	}
}

// Adds a message to the outgoing packet for the destination. Returns true if the message fits with room
// for the final zero bit. A change of address sends the old packet first. If the message leaves no room
// for the final zero bit, the gateway sends the earlier messages and retries. A message too large for a
// fresh packet returns false and leaves the empty packet pending.
// @retail 0x7b140
bool __stdcall network_message_out_of_band_queue(void *gateway_object, long destination, long type, long size, void *message)
{
	s_network_message_gateway *gateway = (s_network_message_gateway *)gateway_object;
	const s_network_address_and_port *address = (const s_network_address_and_port *)destination;
	bool result = false;
	if (gateway->outgoing_packet_pending)
	{
		const s_network_address_and_port *pending = &gateway->outgoing_packet_address;
		short length = MIN(pending->address_length, address->address_length);
		if (!(pending->address_length > 0 && pending->address_length == address->address_length &&
			memcmp(pending, address, length) == 0))
			network_message_gateway_send_pending_messages(gateway);
	}
	for (;;)
	{
		bool fresh_packet = false;
		if (!gateway->outgoing_packet_pending)
		{
			stream_set_buffer(&gateway->outgoing_packet, gateway->outgoing_packet_storage, k_maximum_packet_bytes);
			gateway_stream_begin(&gateway->outgoing_packet);
			gateway->outgoing_packet_address = *address;
			gateway->outgoing_packet_pending = true;
			fresh_packet = true;
		}

		// The header and body must fit together.
		stream_save_position(&gateway->outgoing_packet);
		stream_write_bit(&gateway->outgoing_packet, true);
		c_network_message_type_table *codecs = gateway->codec_table;
		network_message_write_header(&gateway->outgoing_packet, type, size);
		codecs->m_types[type].encode(&gateway->outgoing_packet, size, message);
		s_bitstream *stream = &gateway->outgoing_packet;
		if (stream->bit_position + 1 <= stream->size_in_bytes << k_bits_per_byte_shift)
		{
			stream->checkpoint_count--;
			result = true;
			break;
		}

		// Only a packet with earlier messages can gain space by flushing.
		if (fresh_packet)
		{
			stream->bitstream_pop_saved_position(true);
			break;
		}
		stream->bitstream_pop_saved_position(true);
		network_message_gateway_send_pending_messages(gateway);
	}
	return result;
}

// Reads a received packet and passes each decoded message to the dispatcher if there is one.
// Returns false if the packet starts with the debug marker 'debg' or a message fails to decode, and
// true otherwise. Messages before a failure have already been passed on. A missing final zero bit
// can go undetected.
// @retail 0x7afd0
bool s_network_message_gateway::read_packet(const s_network_address_and_port *address, s_bitstream *stream)
{
	bool result = true;
	unsigned __int64 decoded_message[k_decoded_message_bytes / sizeof(unsigned __int64)];

	// Peek at the marker, then rewind to the first message bit.
	stream->mode = _bitstream_mode_reading;
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	if (bitstream_read_number(stream, k_stream_dword_bits) == k_debug_marker)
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
			c_network_message_type_table *codecs = codec_table;
			bool decoded = false;
			if (network_message_read_header(stream, &type, codecs, &size))
			{
				memset(decoded_message, 0, size);
				decoded = codecs->m_types[type].decode(stream, size, decoded_message);
			}
			result = decoded;
			if (!result)
				break;
			if (dispatcher)
				dispatcher->dispatch_message_from_address(address, type, decoded_message);
		}
		if (result)
			stream->mode = _bitstream_mode_read;
	}
	else
		result = false;
	return result;
}
