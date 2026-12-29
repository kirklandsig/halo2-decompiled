// @flags /O2 /Ob1 /arch:SSE /Gr
/* Two streams share the packets of a connection. The acknowledgement stream numbers the packets,
   finds out which ones arrived and estimates the round trip time. The message stream splits and
   reassembles messages and requeues fragments from lost packets. Both keep windows, ranges of
   sequence numbers that can include gaps. The functions of the two streams are mixed in this file.
   For messages, start at message_stream_queue_message and message_stream_read_message near the end.
   For packets, start at allocate_sequence, write_packet and read_packet of
   c_network_acknowledgement_stream. get_next_event then gives the outcome of each numbered packet.
   Both streams begin with the fields of s_network_stream_header up to and including m_owner. The later
   fields of that header, codec_table and m_outgoing_window, exist only in the message stream.
   Functions that take a header cast it back to the owning stream. */

#include "base_definitions.h"
#include "globals.h"
#include "link_connection.h"
#include "network_configuration_records.h"
#include "bitstream.h"
#include "network_message_types.h"
#include "network_streams.h"
#include "layout_checks.h"
#include <xtl.h>
#include <stdlib.h>
#include <string.h>
#include "network_heap.h"
#include "sequence_window.h"
#include "session_channel_observer.h"
#include "message_type_and_size.h"
#include "crc.h"
#include "bitstream_vectors.h"
#include "bit_vector.h"

#define k_milliseconds_per_second 1000

/* How sequence numbers, lengths and gaps are packed into bits.
   Both streams send only the low bits of a sequence number or, for fragments, a step from
   the previous fragment. Expand incoming low bits to the number nearest the upper bound of the
   receive or incoming window, choosing the higher on a tie. For receipt reports, choose the most recent
   matching number we could have sent. */
enum
{
	k_fragment_sequence_bits = 10,
	k_fragment_sequence_count = 1 << k_fragment_sequence_bits,
	k_fragment_sequence_tolerance = 384,    /* allowed distance outside the window for low bits */
	k_fragment_step_bits = 4,               /* the distance from the fragment before, minus one */
	k_maximum_fragment_step = 1 << k_fragment_step_bits,
	k_fragment_length_bits = 8,
	k_fragment_end_bits = 2,

	k_packet_sequence_bits = 8,
	k_packet_sequence_count = 1 << k_packet_sequence_bits,
	k_packet_distance_bits = 7,
	k_packet_header_bits = 1 + k_packet_sequence_bits + k_packet_distance_bits,
	k_gap_format_bits = 2,
	k_extended_gap_format_bits = 3,
	k_gap_mask_bits = 8,                   /* packets before the newest in the short mask */
	k_gap_place_bits = 3,                  /* the position of a single gap */
	k_long_gap_mask_length_bits = 7,       /* a longer mask starts with its number of bits */
	k_long_gap_mask_dwords = k_sent_packet_window_size / k_stream_dword_bits,
	k_packet_received_flag = 1,          /* in a receive slot, a set bit means the packet arrived */

	k_maximum_message_bytes = 0xffff,
	k_message_byte_alignment = 1,
	k_crc_initial = -1
};

/* One message as the fragments carry it: the checksum, then the encoded header and body.
   The checksum covers the whole message, including the header in the encoded bytes. */
struct s_stream_message_payload
{
	dword crc;
	byte encoded_message[k_maximum_message_bytes];
};
CHECK_OFFSET(s_stream_message_payload, encoded_message, sizeof(dword));

// Count the sequences in the window, including gaps left by out-of-order arrivals.
// The first slot holds last_retired + 1.
static inline long sequence_window_count(s_sequence_window const *window)
{
	return window->newest - window->last_retired;
}

// Returns the oldest slot in the ring buffer, or NONE for an empty window.
static inline long sequence_window_first(s_sequence_window const *window)
{
	return window->count == 0 ? NONE : window->head;
}

// Returns the slot for a sequence, or NONE outside the window.
static inline long sequence_window_index(s_sequence_window const *window, long sequence)
{
	long index = NONE;
	if (sequence > window->last_retired && sequence <= window->newest)
	{
		long offset = sequence - window->last_retired - 1;
		index = (offset + sequence_window_first(window)) % window->capacity;
	}
	return index;
}

// Empties the window and treats the given sequence as the last one retired.
static inline void sequence_window_reset(s_sequence_window *window, long sequence)
{
	window->newest = sequence;
	window->last_retired = sequence;
	window->head = 0;
	window->count = 0;
}

// Opens an empty window immediately after the given sequence.
static inline void sequence_window_initialize(s_sequence_window *window, long sequence)
{
	sequence_window_reset(window, sequence);
	window->valid = true;
}

// Adds slots up to and including a newer sequence, leaving space for any gaps.
static inline void sequence_window_extend(s_sequence_window *window, long sequence)
{
	if (sequence > window->newest)
	{
		window->count += sequence - window->newest;
		window->newest = sequence;
	}
}

// Retire through the given sequence. Advancing beyond the slot count moves only the lower bound.
// The packet loops inline the window advance to match the original's code.
static inline void sequence_window_advance(s_sequence_window *window, long sequence)
{
	long advance = sequence - window->last_retired;
	if (advance > 0)
	{
		if (window->count >= advance)
		{
			window->head = (window->head + advance) % window->size;
			window->count -= advance;
		}
		window->last_retired = sequence;
	}
}

// Return true if the stream is active and has an error that requires the connection to close.
// In that case, write the reason if the caller supplies a pointer.
// @retail 0x81410
bool c_network_acknowledgement_stream::should_close(long *reason)
{
	bool result = false;
	if (m_active && has_error)
	{
		result = true;
		if (reason)
			*reason = _link_connection_close_reason_acknowledgement_error;
	}
	return result;
}

// Returns true for an active stream with a message error and supplies the close reason if requested.
// @retail 0x814c0
bool c_network_message_stream::should_close(long *reason)
{
	bool result = false;
	if (m_active && has_error)
	{
		result = true;
		if (reason)
			*reason = _link_connection_close_reason_message_error;
	}
	return result;
}

// Return the network time in milliseconds. Connections share one clock reading during a network update.
// The clock wraps as an unsigned value.
static inline dword network_time_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

// Releases a block to a network heap and lowers its count of allocations. A null block is passed to the
// allocator too, but the count stays.
// The original compiler needs the allocator local and the forced inline call here.
static __forceinline void network_heap_release_block(s_allocator_globals *heap, void *block)
{
	c_allocator *heap_allocator = heap->allocator;
	heap_allocator->release(block, NONE);
	if (block)
		heap->count--;
}

/* Release a block from the network heap.
   The unused block query before release matches the original's code. */
static inline void free_block(void *block)
{
	long block_size;
	if (!g_network_heap.allocator->allocator->get_info(block, &block_size))
		block_size = NONE;
	network_heap_release_block(g_network_heap.allocator, block);
}

// Empty the window, set both sequence bounds to zero and mark the window valid.
// Resetting both fragment queues uses this forced inline form with a fixed starting sequence.
static __forceinline void sequence_window_restart(s_sequence_window *window)
{
	window->newest = 0;
	window->last_retired = 0;
	window->head = 0;
	window->count = 0;
	window->valid = true;
}

// Reset both queues. If the stream is active, free outgoing fragments and those awaiting reassembly.
// @retail 0x94bf0
void message_stream_reset(s_network_stream_header *header)
{
	c_network_message_stream *stream = (c_network_message_stream *)header;
	if (stream->m_active)
	{
		// Release outgoing fragments, including any still waiting for a delivery report.
		// Both loops query each block inline to match the original's code. The results are discarded.
		if (sequence_window_count(&stream->m_outgoing_window))
		{
			for (long sequence = stream->m_outgoing_window.last_retired + 1;
				sequence <= stream->m_outgoing_window.newest; sequence++)
			{
				s_outgoing_fragment *fragment;
				long index = sequence_window_index(&stream->m_outgoing_window, sequence);
				fragment = 0;
				if (index != NONE)
					fragment = &stream->m_outgoing_fragments[index];
				stream->m_outgoing_bytes -= fragment->size;
				void *block = fragment->data;
				{
					long block_size;
					if (!g_network_heap.allocator->allocator->get_info(block, &block_size))
						block_size = NONE;
				}
				network_heap_release_block(g_network_heap.allocator, block);
				fragment->data = 0;
			}
		}

		// Only occupied slots in the incoming window own storage.
		if (sequence_window_count(&stream->m_incoming_window))
		{
			for (long sequence = stream->m_incoming_window.last_retired + 1;
				sequence <= stream->m_incoming_window.newest; sequence++)
			{
				s_incoming_fragment *fragment;
				long index = sequence_window_index(&stream->m_incoming_window, sequence);
				fragment = 0;
				if (index != NONE)
					fragment = &stream->m_incoming_fragments[index];
				if (fragment->data)
				{
					stream->m_incoming_bytes -= fragment->size;
					void *block = fragment->data;
					long block_size;
					if (!g_network_heap.allocator->allocator->get_info(block, &block_size))
						block_size = NONE;
					network_heap_release_block(g_network_heap.allocator, block);
					fragment->data = 0;
				}
			}
		}
	}

	// Both directions start again at the first fragment.
	stream->has_error = false;
	sequence_window_restart(&stream->m_outgoing_window);
	sequence_window_restart(&stream->m_incoming_window);
	stream->m_outgoing_bytes = 0;
	stream->m_incoming_bytes = 0;
}

// Tells whether any fragment waits to be sent. If one does, sets reliable to ask for a numbered packet,
// so the stream can track its delivery.
// @retail 0x94df0
bool c_network_message_stream::has_data(bool *reliable)
{
	bool result = false;
	if (sequence_window_count(&m_outgoing_window))
	{
		for (long sequence = m_outgoing_window.last_retired + 1; sequence <= m_outgoing_window.newest; sequence++)
		{
			s_outgoing_fragment *fragment;
			long index = sequence_window_index(&m_outgoing_window, sequence);
			fragment = 0;
			if (index != NONE)
				fragment = &m_outgoing_fragments[index];
			if (fragment->flags & _outgoing_fragment_queued_flag)
			{
				result = true;
				break;
			}
		}
	}
	if (result)
		*reliable = true;
	return result;
}

// Return the two bits needed for the fragment list's end marker, even when the list is empty.
// @retail 0x94e80
long c_network_message_stream::reserve_bits(long capacity, long available)
{
	return k_fragment_end_bits;
}

// Finds the incoming slot of a sequence, or NULL outside the window. A sequence inside the window has a slot even if
// its fragment has yet to arrive.
// @retail 0x95b70
inline s_incoming_fragment *message_stream_get_fragment(c_network_message_stream *stream, long sequence)
{
	s_incoming_fragment *result;
	long index = sequence_window_index(&stream->m_incoming_window, sequence);
	result = 0;
	if (index != NONE)
		result = &stream->m_incoming_fragments[index];
	return result;
}

// Stores a fragment that came in and opens empty slots for any missing ones before it.
// Returns true if the fragment is stored now or was stored or retired before.
// Returns false if the fragment needs a slot or storage that it cannot get.
// Any slots opened before failure stay open.
// @retail 0x95bc0
bool message_stream_add_fragment(c_network_message_stream *stream, long sequence, bool is_final_fragment,
	word bit_count, void const *fragment_data, long fragment_size)
{
	if (sequence <= stream->m_incoming_window.last_retired)
		return true;

	// Open empty slots through the requested sequence, up to the window limit.
	while (stream->m_incoming_window.newest < sequence &&
		sequence_window_count(&stream->m_incoming_window) < stream->m_incoming_window.capacity)
	{
		long next = stream->m_incoming_window.newest + 1;
		sequence_window_extend(&stream->m_incoming_window, next);
		s_incoming_fragment *fragment;
		long index = sequence_window_index(&stream->m_incoming_window, next);
		fragment = 0;
		if (index != NONE)
			fragment = &stream->m_incoming_fragments[index];
		memset(fragment, 0, sizeof(*fragment));
	}

	s_incoming_fragment *fragment = message_stream_get_fragment(stream, sequence);
	if (fragment)
	{
		if (!(fragment->flags & _incoming_fragment_received_flag))
		{
			void *block = network_heap_allocate(fragment_size);
			if (!block)
				return false;
			fragment->flags |= _incoming_fragment_received_flag;
			if (is_final_fragment)
				fragment->flags |= _incoming_fragment_last_flag;
			else
				fragment->flags &= ~_incoming_fragment_last_flag;
			fragment->data = block;
			fragment->bit_count = bit_count;
			fragment->size = (byte)fragment_size;
			memcpy(block, fragment_data, fragment_size);
			stream->m_incoming_bytes += fragment_size;
		}
		return true;
	}
	return false;
}

// Write queued fragments to a numbered packet, leaving room for the end marker,
// later clients and the padding flag. Return true if a fragment stays queued for lack of room.
// Set the stream error if even the first fragment fails to fit.
// @retail 0x94e90
bool c_network_message_stream::write_packet(
	long packet_sequence, s_bitstream *stream, long stream_bits, long reserved_bits)
{
	bool fragment_deferred = false;
	if (packet_sequence != NONE)
	{
		if (sequence_window_count(&m_outgoing_window))
		{
			// Walk the queue in order, skipping fragments still in flight.
			long previous_sequence = NONE;
			for (long sequence = m_outgoing_window.last_retired + 1; sequence <= m_outgoing_window.newest; sequence++)
			{
				long index = sequence_window_index(&m_outgoing_window, sequence);
				s_outgoing_fragment *fragment = 0;
				if (index != NONE)
					fragment = &m_outgoing_fragments[index];
				if (fragment->flags & _outgoing_fragment_queued_flag)
				{
					// Save the position before trying this fragment.
					// The position and count are written separately to match the original's code.
					long step = sequence - previous_sequence;
					stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
					stream->checkpoint_count++;

					// Encode the step from the last fragment when it fits, otherwise send the low sequence bits.
					if (previous_sequence != NONE && step <= k_maximum_fragment_step)
					{
						if (step == 1)
						{
							stream_write_bit(stream, true);
							stream_write_bit(stream, true);
						}
						else
						{
							stream_write_bit(stream, true);
							stream_write_bit(stream, false);
							stream_write_checked(stream, step - 1, k_fragment_step_bits);
						}
					}
					else
					{
						stream_write_bit(stream, false);
						stream_write_bit(stream, true);
						stream_write_checked(stream, sequence & (k_fragment_sequence_count - 1), k_fragment_sequence_bits);
					}

					// Only the last fragment needs a length. All the others fill a block.
					if (fragment->flags & _outgoing_fragment_last_flag)
					{
						stream_write_bit(stream, true);
						stream_write_checked(stream, fragment->bit_count - 1, k_fragment_length_bits);
					}
					else
						stream_write_bit(stream, false);
					bitstream_write_buffer(stream, fragment->data, fragment->bit_count);

					// Undo the fragment if it crowds out the end marker or reserved bits.
					if ((stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position < reserved_bits + k_fragment_end_bits)
					{
						if (previous_sequence == NONE)
							has_error = true;
						fragment_deferred = true;
						stream->bitstream_pop_saved_position(true);
						break;
					}

					// The packet's delivery report now decides whether to retry this fragment.
					stream->checkpoint_count--;
					fragment->flags = (fragment->flags & ~_outgoing_fragment_queued_flag) | _outgoing_fragment_sent_flag;
					fragment->packet_sequence = packet_sequence;
					previous_sequence = sequence;
				}
			}
		}

		// Two zero bits end even an empty list.
		stream_write_bit(stream, false);
		stream_write_bit(stream, false);
	}
	return fragment_deferred;
}

// Reads a numbered packet's message fragments into the incoming window unless the bitstream is skipping.
// Returns an e_packet_read_result. Later fragments can give their sequence relative to the previous one.
// Rejection leaves earlier fragments in the incoming window.
// @retail 0x951c0
long c_network_message_stream::read_packet(long *packet_sequence, s_bitstream *stream)
{
	long packet_result = _packet_read_done;
	long fragment_result = packet_result;
	long previous_sequence = NONE;
	if (*packet_sequence != NONE)
	{
		for (;;)
		{
			// Read both prefix bits against the same limit.
			long prefix_capacity = stream->size_in_bytes;
			prefix_capacity <<= k_bits_per_byte_shift;
			long position = stream->bit_position;
			bool relative = false;
			if (STREAM_HOLDS_BIT(position, prefix_capacity))
				relative = (stream->data[position / k_stream_bits_per_byte] &
					(1 << (position % k_stream_bits_per_byte))) != 0;
			stream->bit_position = position + 1;
			long second_position = stream->bit_position;
			bool second_bit = false;
			if (STREAM_HOLDS_BIT(second_position, prefix_capacity))
				second_bit = (stream->data[second_position / k_stream_bits_per_byte] &
					(1 << (second_position % k_stream_bits_per_byte))) != 0;
			stream->bit_position = second_position + 1;

			// In wire order, 00 ends the list, 01 gives low sequence bits, 10 gives step minus one
			// and 11 advances by one. Unless skipping, both steps need a predecessor in this packet.
			long sequence = NONE;
			if (!relative)
			{
				if (!second_bit)
					break;
				long low_sequence = bitstream_read_number(stream, k_fragment_sequence_bits);
				if (stream->mode != _bitstream_mode_skipping)
				{
					long delta = low_sequence - (m_incoming_window.newest & (k_fragment_sequence_count - 1));
					if (delta > k_fragment_sequence_count / 2)
						delta -= k_fragment_sequence_count;
					else if (delta <= -(k_fragment_sequence_count / 2))
						delta += k_fragment_sequence_count;
					sequence = delta + m_incoming_window.newest;
					if (sequence - m_incoming_window.newest > k_fragment_sequence_tolerance ||
						m_incoming_window.last_retired - sequence > k_fragment_sequence_tolerance)
					{
						fragment_result = _packet_read_rejected;
						break;
					}
				}
			}
			else if (!second_bit)
			{
				long step_minus_one = bitstream_read_number(stream, k_fragment_step_bits);
				if (stream->mode != _bitstream_mode_skipping)
				{
					if (previous_sequence == NONE)
					{
						fragment_result = _packet_read_malformed;
						break;
					}
					sequence = step_minus_one + previous_sequence + 1;
				}
			}
			else if (stream->mode != _bitstream_mode_skipping)
			{
				if (previous_sequence == NONE)
				{
					fragment_result = _packet_read_malformed;
					break;
				}
				sequence = previous_sequence + 1;
			}
			previous_sequence = sequence;

			// A final fragment carries its bit count minus one, even for a full block.
			long length_capacity = stream->size_in_bytes;
			length_capacity <<= k_bits_per_byte_shift;
			long last_flag_position = stream->bit_position;
			bool is_final_fragment = false;
			if (STREAM_HOLDS_BIT(last_flag_position, length_capacity))
				is_final_fragment = (stream->data[last_flag_position / k_stream_bits_per_byte] &
					(1 << (last_flag_position % k_stream_bits_per_byte))) != 0;
			stream->bit_position = last_flag_position + 1;
			long fragment_bits;
			long fragment_size;
			if (is_final_fragment)
			{
				fragment_bits = bitstream_read_number(stream, k_fragment_length_bits) + 1;
				fragment_size = (fragment_bits + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
			}
			else
			{
				fragment_bits = k_stream_fragment_bits;
				fragment_size = k_stream_fragment_size;
			}

			// Skipping consumes the payload without reserving a slot in the incoming window.
			byte fragment_data[k_stream_fragment_size];
			bitstream_read_buffer(stream, fragment_data, fragment_bits);
			if (stream->mode != _bitstream_mode_skipping &&
				!message_stream_add_fragment(this, sequence, is_final_fragment, (word)fragment_bits, fragment_data, fragment_size))
			{
				fragment_result = _packet_read_rejected;
				break;
			}
		}
		packet_result = fragment_result;
	}
	return packet_result;
}

// Forgets all packets in both directions and restores the initial round trip estimates.
// The low eight bits of the scaled clock seed the send window. The receive window stays invalid
// until a packet from the peer establishes its starting sequence.
// @retail 0x95cf0
void acknowledgement_stream_reset(s_network_stream_header *header)
{
	c_network_acknowledgement_stream *stream = (c_network_acknowledgement_stream *)header;
	stream->has_error = false;
	long sequence = (dword)(g_network_configuration.sequence_clock_rate * network_time_now())
		/ k_milliseconds_per_second & (k_packet_sequence_count - 1);

	// The order of these writes matches the original's code.
	*(volatile long *)&stream->m_send_window.newest = sequence;
	*(volatile long *)&stream->m_send_window.last_retired = sequence;
	*(volatile long *)&stream->m_send_window.head = 0;
	stream->m_send_window.count = 0;
	stream->m_send_window.valid = true;
	sequence_window_reset(&stream->m_receive_window, 0);
	*(volatile bool *)&stream->m_receive_window.valid = false;
	*(volatile long *)&stream->m_last_processed_sequence = sequence;

	// Retransmission starts with the configured times. Losses can add backoff before the first reply.
	stream->m_outstanding_bytes = 0;
	stream->last_ack_sent = 0;
	stream->peer_window_base = 0;
	stream->m_last_acknowledgement_time = 0;
	stream->m_last_round_trip = 0;
	stream->m_last_round_trip_sequence = 0;
	stream->peer_has_processed_all_sends = false;
	stream->m_highest_acknowledged_sequence = sequence - 1;
	stream->is_send_window_clear = true;
	stream->m_round_trip_minimum = g_network_configuration.initial_minimum_reply_time;
	stream->m_round_trip_average = g_network_configuration.initial_average_reply_time;
	stream->m_round_trip_deviation = g_network_configuration.initial_reply_deviation_time;
	stream->m_timeout = g_network_configuration.initial_retransmission_time;
	stream->m_backoff = 0;
}

// Return true if the stream needs to report receipts or still needs to advertise its send window.
// A receipt report is due if the last one did not cover the receive window's upper bound or if the peer
// has not yet said that it has processed packets through that bound. The bound can pass missing packets.
// Even after processing the last send, the stream can still need to report that fact.
// Acknowledgements alone can trigger a packet without requesting a new sequence number.
// @retail 0x95dc0
bool c_network_acknowledgement_stream::has_data(bool *reliable)
{
	bool result = false;
	if (m_receive_window.valid &&
		(last_ack_sent < m_receive_window.newest || peer_window_base < m_receive_window.newest))
	{
		result = true;
	}
	if (!is_send_window_clear)
		result = true;
	return result;
}

// Advance the receive window past consecutive received packets. Stop at the first gap.
// @retail 0x96c50
void c_network_acknowledgement_stream::advance_receive_window()
{
	if (m_receive_window.valid && sequence_window_count(&m_receive_window))
	{
		do
		{
			long sequence = m_receive_window.last_retired + 1;
			word *receipt;
			long index = sequence_window_index(&m_receive_window, sequence);
			receipt = 0;
			if (index != NONE)
				receipt = &m_receipts[index];
			if (!(*receipt & k_packet_received_flag))
				break;
			sequence_window_advance(&m_receive_window, sequence);
		}
		while (sequence_window_count(&m_receive_window));
	}
}

// Returns an estimate of the bits that write_packet will use for the header and the gaps, after
// advancing past received packets. The estimate omits the acknowledged sequence and, with no gaps,
// the bit that says whether the peer has processed all its sends. A long report needs one mask bit
// per slot except the newest.
// @retail 0x95df0
long c_network_acknowledgement_stream::reserve_bits(long capacity, long available)
{
	advance_receive_window();
	if (m_receive_window.valid)
	{
		if (!sequence_window_count(&m_receive_window))
			return k_packet_header_bits + k_gap_format_bits;
		if (sequence_window_count(&m_receive_window) <= k_gap_mask_bits + 1)
			return k_packet_header_bits + k_gap_format_bits + k_gap_mask_bits;
		return sequence_window_count(&m_receive_window) + k_packet_header_bits +
			(k_extended_gap_format_bits - 1) + k_long_gap_mask_length_bits;
	}
	return k_packet_header_bits + k_extended_gap_format_bits;
}

// Finds the record of a sent packet, or NULL, since an acknowledgement can refer to a packet that has already left
// the send window.
// @retail 0x966d0
inline s_sent_packet *acknowledgement_stream_get_sent_packet(c_network_acknowledgement_stream *stream, long sequence)
{
	s_sent_packet *result;
	long index = sequence_window_index(&stream->m_send_window, sequence);
	result = 0;
	if (index != NONE)
		result = &stream->m_sent_packets[index];
	return result;
}

// Records the size of a sent packet in bytes and counts it against the outstanding bytes until its turn
// in send order. A second call counts it again.
// @retail 0x96810
void acknowledgement_stream_set_packet_size(c_network_acknowledgement_stream *stream, long sequence, long size)
{
	// Keep the slot lookup inline here for the original compiler.
	s_sent_packet *packet;
	long index = sequence_window_index(&stream->m_send_window, sequence);
	packet = 0;
	if (index != NONE)
		packet = &stream->m_sent_packets[index];
	packet->size = size;
	stream->m_outstanding_bytes += size;
}

// Moves the receive window along with the peer's send window and expands the packet's eight-bit
// sequence around the receive window's upper bound.
// Even an unnumbered packet carries the distance back to the last packet the peer processed
// in send order. A rejected packet can still advance the receive window.
// @retail 0x96710
long c_network_acknowledgement_stream::apply_peer_send_window(
	long *packet_sequence, long sequence, bool has_sequence, long distance)
{
	// Taking the address keeps the distance in its argument slot.
	long const *peer_distance = &distance;
	if (!m_receive_window.valid)
	{
		sequence_window_initialize(&m_receive_window, sequence - 1);
	}
	long newest = m_receive_window.newest;
	long delta = sequence - (newest & (k_packet_sequence_count - 1));
	if (delta > k_packet_sequence_count / 2)
		delta -= k_packet_sequence_count;
	else if (delta <= -(k_packet_sequence_count / 2))
		delta += k_packet_sequence_count;
	long peer_sequence = m_receive_window.newest + delta;
	if (has_sequence)
		*packet_sequence = peer_sequence;
	else
		*packet_sequence = NONE;

	// Drop gaps through the last packet the peer has processed in send order.
	// The peer can still keep those packets in its send window.
	peer_has_processed_all_sends = *peer_distance == 0;
	long peer_base = peer_sequence - *peer_distance;
	peer_window_base = peer_base > peer_window_base ? peer_base : peer_window_base;
	if (m_receive_window.newest <= peer_base)
	{
		sequence_window_initialize(&m_receive_window, peer_base);
	}
	else
	{
		while (m_receive_window.last_retired < peer_base)
			sequence_window_advance(&m_receive_window, m_receive_window.last_retired + 1);
	}

	// Only an unnumbered packet may sit exactly on the lower bound.
	if (peer_sequence <= m_receive_window.last_retired)
	{
		if (peer_sequence != m_receive_window.last_retired || has_sequence)
			return _packet_read_rejected;
	}
	return _packet_read_done;
}

// Mark a numbered packet received, leaving gaps for missing packets. Ignore NONE.
// @retail 0x96860
void c_network_acknowledgement_stream::mark_received(long sequence)
{
	if (sequence != NONE)
	{
		while (sequence > m_receive_window.newest)
		{
			sequence_window_extend(&m_receive_window, m_receive_window.newest + 1);
			word *receipt;
			long index = sequence_window_index(&m_receive_window, m_receive_window.newest);
			receipt = 0;
			if (index != NONE)
				receipt = &m_receipts[index];
			*receipt = 0;
		}
		word *receipt;
		long index = sequence_window_index(&m_receive_window, sequence);
		receipt = 0;
		if (index != NONE)
			receipt = &m_receipts[index];
		if (!(*receipt & k_packet_received_flag))
			*receipt |= (long)k_packet_received_flag;
	}
}

// Apply the peer's receipt report to our sent packets. The upper bound counts as received.
// Set bits mark missing packets, starting with the packet just before that bound.
// Each new receipt supplies a round trip time. Reports more than stale_ack_tolerance packets
// behind the send window's lower bound return _packet_read_rejected.
// @retail 0x96910
long c_network_acknowledgement_stream::apply_acknowledgements(
	long sequence, long bit_count, dword const *missing_bits, bool peer_confirms_all_sends_processed)
{
	long result = _packet_read_done;

	// Expand the low bits to the most recent matching sequence we could have sent.
	long later_sends = (m_send_window.newest & (k_packet_sequence_count - 1)) - sequence;
	if (later_sends < 0)
		later_sends += k_packet_sequence_count;
	long acknowledged = m_send_window.newest - later_sends;

	// Use the last processed sequence at send time, or the current one if the packet has retired.
	s_sent_packet *acknowledged_packet = acknowledgement_stream_get_sent_packet(this, acknowledged);
	long base_at_send;
	if (acknowledged_packet)
		base_at_send = acknowledged - acknowledged_packet->distance;
	else
		base_at_send = m_last_processed_sequence;
	is_send_window_clear = false;
	if (acknowledged <= m_send_window.last_retired)
	{
		if (acknowledged < m_send_window.last_retired - g_network_configuration.stale_ack_tolerance)
			result = _packet_read_rejected;
	}
	else
	{
		// Bit zero describes the packet before the reported upper bound.
		long first_mask_sequence = acknowledged - 1;
		for (long current = acknowledged; current > m_send_window.last_retired; current--)
		{
			long bit = first_mask_sequence - current;
			s_sent_packet *packet = acknowledgement_stream_get_sent_packet(this, current);
			if (!(packet->flags & _sent_packet_acknowledged_flag))
			{
				bool delivered;
				if (current == acknowledged)
					delivered = true;
				else if (bit < bit_count)
					delivered = (missing_bits[bit >> k_bit_vector_dword_shift] & (1 << (bit & k_bit_vector_dword_mask))) == 0;
				else
				{
					delivered = true;
					// Beyond the mask, leave a packet alone if we had already processed it when we sent the
					// acknowledged one. The peer drops gaps up to there, so its report cannot show them as missing.
					if (current <= m_last_processed_sequence && current <= base_at_send)
						delivered = false;
				}

				// A late receipt still contributes a round trip sample.
				if (delivered)
				{
					long sent_at = packet->time;
					packet->flags |= _sent_packet_acknowledged_flag;
					long event_type;
					if (packet->flags & _sent_packet_lost_flag)
						event_type = _packet_event_found_after_loss;
					else
						event_type = _packet_event_delivered_early;
					packet->elapsed_time = network_time_now() - sent_at;
					update_round_trip(event_type, packet->elapsed_time, current, network_time_now());
				}
			}
		}
	}

	// The peer knows that we have processed every send, so nothing about the send window is left to tell it.
	if (acknowledged == m_send_window.newest && m_last_processed_sequence == m_send_window.newest &&
		peer_confirms_all_sends_processed)
		is_send_window_clear = true;
	return result;
}

// Read the sequence for later readers and apply the peer's receipt report if present.
// @retail 0x96360
long c_network_acknowledgement_stream::read_packet(long *packet_sequence, s_bitstream *stream)
{
	// The connection gives this reader a writable sequence. Later readers use the result.
	long *sequence_out = packet_sequence;
	long result = _packet_read_done;
	if (should_close(0))
		return _packet_read_rejected;

	// An unnumbered packet still tells us how far the peer's window extends.
	bool has_sequence = bitstream_read_flag(stream);
	long peer_sequence = bitstream_read_number(stream, k_packet_sequence_bits);
	long distance = bitstream_read_number(stream, k_packet_distance_bits);
	if (stream->mode == _bitstream_mode_skipping)
		*sequence_out = has_sequence ? m_send_window.newest : NONE;
	else
	{
		result = apply_peer_send_window(sequence_out, peer_sequence, has_sequence, distance);
		if (result)
			return result;
	}

	long ack_sequence = bitstream_read_number(stream, k_packet_sequence_bits);
	bool peer_confirms_all_sends_processed = false;

	// In wire order, 00 means no gaps, and the next bit echoes whether we last said that we had processed all sends.
	// 10 gives an eight-bit mask, 01 a single gap, 110 a longer mask and 111 no report.
	bool format_low = bitstream_read_flag(stream);
	bool format_high = bitstream_read_flag(stream);
	dword missing_bits[k_long_gap_mask_dwords];
	memset(missing_bits, 0, sizeof(missing_bits));
	long bit_count;
	if (!format_low && !format_high)
	{
		bit_count = 0;
		peer_confirms_all_sends_processed = bitstream_read_flag(stream);
	}
	else if (format_low && !format_high)
	{
		bit_count = 0;
		for (long bit_index = 0; bit_index < k_gap_mask_bits; bit_index++)
		{
			if (bitstream_read_flag(stream))
			{
				missing_bits[0] |= 1 << bit_index;
				bit_count = bit_index + 1;
			}
		}
	}
	else if (!format_low && format_high)
	{
		long bit_index = bitstream_read_number(stream, k_gap_place_bits);
		missing_bits[0] |= 1 << bit_index;
		bit_count = bit_index + 1;
	}
	else
	{
		if (bitstream_read_flag(stream))
			return result;
		bit_count = bitstream_read_number(stream, k_long_gap_mask_length_bits);
		for (long bit_index = 0; bit_index < bit_count; bit_index++)
		{
			if (bitstream_read_flag(stream))
				missing_bits[bit_index >> k_bit_vector_dword_shift] |= 1 << (bit_index & k_bit_vector_dword_mask);
			else
				missing_bits[bit_index >> k_bit_vector_dword_shift] &= ~(1 << (bit_index & k_bit_vector_dword_mask));
		}
	}

	// Only a real read updates delivery and round trip times.
	if (stream->mode != _bitstream_mode_skipping)
		return apply_acknowledgements(ack_sequence, bit_count, missing_bits, peer_confirms_all_sends_processed);
	return result;
}

// Update round trip estimates and the retransmission timeout in milliseconds on acknowledgement.
// The timeout follows the average round trip time plus a margin for variation.
// Loss increases the extra wait before retransmission. An acknowledgement reduces it.
// The only caller passes acknowledgements. process_next_outcome adds the wait for a loss itself.
// @retail 0x96d80
void c_network_acknowledgement_stream::update_round_trip(
	long event_type, long round_trip_time, long sequence, long now)
{
	if (event_type == _packet_event_delivered || event_type == _packet_event_delivered_early ||
		event_type == _packet_event_found_after_loss)
	{
		m_last_acknowledgement_time = now;
		m_last_round_trip = round_trip_time;
		m_last_round_trip_sequence = sequence;
		m_highest_acknowledged_sequence = sequence > m_highest_acknowledged_sequence ?
			sequence : m_highest_acknowledged_sequence;
		m_round_trip_minimum = m_round_trip_minimum > round_trip_time ? round_trip_time : m_round_trip_minimum;

		// Smooth the measured time and its absolute deviation separately.
		long average = m_round_trip_average;
		long error = round_trip_time - average;
		m_round_trip_average = (error >> g_network_configuration.rtt_average_shift) + average;
		m_round_trip_deviation = ((abs(error) - m_round_trip_deviation) >>
			g_network_configuration.rtt_deviation_shift) + m_round_trip_deviation;

		// Apply both the minimum margin and the minimum timeout before adding any backoff.
		long margin = m_round_trip_deviation * g_network_configuration.rtt_deviation_multiplier;
		m_timeout = (margin <= g_network_configuration.minimum_timeout_margin_time ?
			g_network_configuration.minimum_timeout_margin_time : margin) + m_round_trip_average;
		m_timeout = m_timeout <= g_network_configuration.minimum_retransmission_time ?
			g_network_configuration.minimum_retransmission_time : m_timeout;
		m_backoff -= g_network_configuration.backoff_decrease_time;
		m_backoff = m_backoff <= 0 ? 0 : m_backoff;
	}
	else if (event_type == _packet_event_lost)
	{
		m_backoff += g_network_configuration.backoff_increase_time;
		m_backoff = m_backoff > g_network_configuration.maximum_backoff_time ?
			g_network_configuration.maximum_backoff_time : m_backoff;
	}
}

// Settles the next packet in send order as delivered or lost, reports it and returns true.
// Returns false if there is no next packet or its outcome is still unknown.
// Timeout plus backoff or a large enough acknowledgement gap establishes loss.
// Reporting the outcome removes the packet's bytes from the outstanding total.
// @retail 0x96b00
bool c_network_acknowledgement_stream::process_next_outcome(
	long *event_type, long *sequence, long *size, long *elapsed_time)
{
	// Taking the output's address keeps the pointer in its argument slot.
	long *const *event_type_reference = &event_type;
	long next = m_last_processed_sequence + 1;
	s_sent_packet *packet;
	long index = sequence_window_index(&m_send_window, next);
	packet = 0;
	if (index != NONE)
		packet = &m_sent_packets[index];
	bool result = false;
	if (packet)
	{
		// A packet reported early still takes its turn before the next one can be processed.
		word flags = packet->flags;
		if (flags & _sent_packet_acknowledged_flag)
		{
			**event_type_reference = (flags & _sent_packet_reported_early_flag) ?
				_packet_event_early_turn : _packet_event_delivered;
			*sequence = next;
			*size = packet->size;
			*elapsed_time = packet->elapsed_time;
			packet->flags |= _sent_packet_delivered_flag;
		}
		else
		{
			long send_time = packet->time;
			long elapsed = network_time_now() - send_time;
			if (elapsed >= m_timeout + m_backoff ||
				m_highest_acknowledged_sequence - next >= g_network_configuration.loss_sequence_gap)
			{
				packet->elapsed_time = elapsed;
				**event_type_reference = _packet_event_lost;
				*sequence = next;
				*size = packet->size;
				*elapsed_time = packet->elapsed_time;
				packet->flags |= _sent_packet_lost_flag;
				// The loss path samples the clock again but discards the reading.
				network_time_now();
				m_backoff += g_network_configuration.backoff_increase_time;
				m_backoff = m_backoff > g_network_configuration.maximum_backoff_time ?
					g_network_configuration.maximum_backoff_time : m_backoff;
			}
		}

		// Only delivery or loss advances the sequence and subtracts the packet size from the byte total.
		word pending_flags = packet->flags;
		if (pending_flags & (_sent_packet_delivered_flag | _sent_packet_lost_flag))
		{
			result = true;
			pending_flags |= _sent_packet_processed_flag;
			packet->flags = pending_flags;
			long remaining_bytes = m_outstanding_bytes;
			m_last_processed_sequence = next;
			remaining_bytes -= packet->size;
			m_outstanding_bytes = remaining_bytes;
		}
	}
	return result;
}

/* Return the next delivery or loss in send order if it is known.
   While that packet waits, look for a later delivery to report early. Skip the newest packet.
   A packet reported early gets another event when its turn comes.
   Return _packet_event_none if there is nothing to report. */
// @retail 0x965e0
long c_network_acknowledgement_stream::get_next_event(long *sequence, long *size, long *elapsed_time)
{
	long event_type = _packet_event_none;
	bool processed_in_order = process_next_outcome(&event_type, sequence, size, elapsed_time);
	long result = event_type;
	if (!processed_in_order && sequence_window_count(&m_send_window))
	{
		// The original compiler needs this second assignment before the scan.
		result = event_type;
		for (long next = m_last_processed_sequence + 1; next < m_send_window.newest; next++)
		{
			s_sent_packet *packet = acknowledgement_stream_get_sent_packet(this, next);
			word flags = packet->flags;
			if ((flags & _sent_packet_acknowledged_flag) && !(flags & _sent_packet_reported_early_flag))
			{
				result = _packet_event_delivered_early;
				*sequence = next;
				*size = packet->size;
				*elapsed_time = packet->elapsed_time;
				packet->flags |= _sent_packet_reported_early_flag;
				break;
			}
		}
	}
	return result;
}

// Open a send slot and return its sequence, or NONE on failure. A full window tries retirement.
// The stream sets an error if no slot is free, the sequence exceeds the highest acknowledgement
// by more than 128 or the distance from the last processed packet exceeds seven bits.
// @retail 0x96510
long c_network_acknowledgement_stream::allocate_sequence(long send_time)
{
	long sequence = NONE;
	if (!should_close(0))
	{
		if (sequence_window_count(&m_send_window) >= m_send_window.capacity)
		{
			long event_type;
			long retired_sequence;
			acknowledgement_stream_retire_oldest(this, true, &event_type, &retired_sequence);
		}

		// Stay within reach of the highest acknowledged sequence and leave room to encode the distance.
		long newest = m_send_window.newest;
		if (m_highest_acknowledged_sequence - newest + k_sent_packet_window_size > 0 &&
			newest - m_send_window.last_retired < m_send_window.capacity &&
			newest - m_last_processed_sequence + 1 < k_sent_packet_window_size)
		{
			sequence = newest + 1;
			sequence_window_extend(&m_send_window, sequence);
			long distance = sequence - m_last_processed_sequence;
			is_send_window_clear = false;
			s_sent_packet *packet = acknowledgement_stream_get_sent_packet(this, sequence);
			memset(packet, 0, sizeof(*packet));
			packet->distance = (word)distance;
			packet->time = send_time;
			packet->elapsed_time = NONE;
		}
		else
		{
			has_error = true;
		}
	}
	return sequence;
}

// Returns true and fills in oldest if the first packet can leave the send window.
static __forceinline bool acknowledgement_stream_can_retire_oldest(
	c_network_acknowledgement_stream *stream, bool force, long *oldest)
{
	bool result = false;
	if (sequence_window_count(&stream->m_send_window))
	{
		long first = stream->m_send_window.last_retired + 1;
		if (first <= stream->m_last_processed_sequence)
		{
			s_sent_packet *packet = acknowledgement_stream_get_sent_packet(stream, first);
			word flags = packet->flags;
			if ((flags & _sent_packet_delivered_flag) || force || (flags & _sent_packet_acknowledged_flag) ||
				network_clock_elapsed(packet->time) >= stream->m_timeout + g_network_configuration.extra_message_retention_time)
			{
				*oldest = first;
				result = true;
			}
		}
	}
	return result;
}

// Takes the oldest packet out of the send window once the stream no longer needs it and returns true.
// On success, give its sequence and _packet_event_forgotten. Otherwise return false with
// _packet_event_none and leave the sequence alone. A delivered packet can go at once.
// A lost packet can retire on a late acknowledgement or once its age reaches the current timeout
// plus the extra retention time.
// Forced retirement skips the wait but still requires the connection to have processed the packet.
// @retail 0x96ce0
bool __stdcall acknowledgement_stream_retire_oldest(
	c_network_acknowledgement_stream *stream, bool force, long *event_type, long *sequence)
{
	// Keep the argument slots and the separate reads of the event pointer for the original compiler.
	c_network_acknowledgement_stream *const *stream_reference = &stream;
	long *volatile *event_type_reference = &event_type;
	bool result = false;
	**event_type_reference = _packet_event_none;
	s_sequence_window *window = &(*stream_reference)->m_send_window;
	long oldest;
	if (acknowledgement_stream_can_retire_oldest(stream, force, &oldest))
	{
		**event_type_reference = _packet_event_forgotten;
		result = true;
		*sequence = oldest;
		sequence_window_advance_to(window, oldest);
	}
	return result;
}

// Mark every fragment the packet carried as delivered or queue it again if the packet was lost.
// Free delivered fragments in order so a gap keeps its place in the window.
// @retail 0x95410
void c_network_message_stream::packet_retired(long packet_sequence, bool delivered)
{
	s_outgoing_fragment *fragment;
	if (sequence_window_count(&m_outgoing_window))
	{
		for (long sequence = m_outgoing_window.last_retired + 1; sequence <= m_outgoing_window.newest; sequence++)
		{
			long index = sequence_window_index(&m_outgoing_window, sequence);
			fragment = 0;
			if (index != NONE)
				fragment = &m_outgoing_fragments[index];
			if (fragment->packet_sequence == packet_sequence)
			{
				fragment->packet_sequence = NONE;
				if (delivered)
					fragment->flags |= _outgoing_fragment_delivered_flag;
				else
					fragment->flags |= _outgoing_fragment_queued_flag;
			}
		}
	}

	// Free only the uninterrupted run of deliveries at the head of the queue.
	while (sequence_window_count(&m_outgoing_window))
	{
		long sequence = m_outgoing_window.last_retired + 1;
		long index = sequence_window_index(&m_outgoing_window, sequence);
		fragment = 0;
		if (index != NONE)
			fragment = &m_outgoing_fragments[index];
		if (!(fragment->flags & _outgoing_fragment_delivered_flag))
			break;
		m_outgoing_bytes -= fragment->size;
		void *block = fragment->data;
		// The original runs the block query even though release takes NONE.
		long block_size;
		if (!g_network_heap.allocator->allocator->get_info(block, &block_size))
			block_size = NONE;
		network_heap_release_block(g_network_heap.allocator, block);
		fragment->data = 0;
		sequence_window_advance(&m_outgoing_window, sequence);
	}
}

// Reset the bitstream for its current mode. Writing also resets the counts of discarded bits and rollbacks.
// When reading or skipping, a reserved marker in the first 32 bits signals an error.
// Otherwise decoding starts at bit zero.
static inline void stream_begin_payload(s_bitstream *stream)
{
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

// Start a zeroed message buffer so unused bits in the final byte are zero for the checksum.
// The mode checks after setting write mode match the original's code.
static __forceinline void stream_begin_writing(s_bitstream *stream, void *buffer, long capacity)
{
	stream->data = (byte *)buffer;
	stream->size_in_bytes = capacity;
	stream->byte_alignment = k_message_byte_alignment;
	stream->mode = _bitstream_mode_writing;
	memset(stream->data, 0, stream->size_in_bytes);
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	long stream_mode = stream->mode;
	if (stream_mode == _bitstream_mode_writing)
	{
		stream->discarded_bit_count = 0;
		stream->rollback_count = 0;
	}
	else if (stream_mode == _bitstream_mode_reading || stream_mode == _bitstream_mode_skipping)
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

// Queue the checksum, header and encoded message in fragments of up to 32 bytes.
// The final fragment carries its exact bit count even if it fills all 32 bytes.
// An error leaves any fragments already queued in place.
// @retail 0x95580
void __stdcall message_stream_queue_message(
	void *message_stream, long message_type, long message_size, void const *message_data)
{
	// Encode the header and body together so both are covered by the checksum.
	s_stream_message_payload payload;
	s_bitstream stream;
	stream_begin_writing(&stream, payload.encoded_message, sizeof(payload.encoded_message));
	c_network_message_stream *self = (c_network_message_stream *)message_stream;
	c_network_message_type_table *types = self->codec_table;

	// Write the header, then the body. The table's encoders take the message without const.
	network_message_write_header(&stream, message_type, message_size);
	types->m_types[message_type].encode(&stream, message_size, (void *)message_data);

	// The fragments include the checksum. The bitstream starts after it.
	long payload_bits = stream.bit_position + k_stream_dword_bits;
	long payload_bytes = (payload_bits + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
	stream.size_in_bytes = (stream.bit_position + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
	long remainder = stream.size_in_bytes % stream.byte_alignment;
	if (remainder)
		stream.size_in_bytes += stream.byte_alignment - remainder;
	stream.mode = _bitstream_mode_written;

	// Both ends include the checksum field in the calculation with all its bits set.
	payload.crc = k_crc_initial;
	crc32_add_bytes(&payload.crc, &payload, payload_bytes);

	// Queue consecutive fragments, starting with the checksum.
	byte const *payload_cursor = (byte const *)&payload;
	long fragment_start_bit = 0;
	bool queued_last_fragment = false;
	while (!queued_last_fragment && !self->should_close(0))
	{
		if (sequence_window_count(&self->m_outgoing_window) < self->m_outgoing_window.capacity)
		{
			long remaining_bits = payload_bits - fragment_start_bit;
			bool is_last;
			long fragment_bits;
			long fragment_size;
			if (remaining_bits <= k_stream_fragment_bits)
			{
				fragment_bits = remaining_bits;
				is_last = true;
				fragment_size = (remaining_bits + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
			}
			else
			{
				is_last = false;
				fragment_bits = k_stream_fragment_bits;
				fragment_size = k_stream_fragment_size;
			}

			// Retry once after compaction. Keep the allocation inline for the original compiler.
			s_allocator_globals *heap = g_network_heap.allocator;
			void *block = heap->allocator->allocate(fragment_size, 0, 0);
			if (!block)
			{
				heap->allocator->compact(0);
				block = heap->allocator->allocate(fragment_size, 0, 0);
			}
			if (block)
				heap->count++;

			// Claim a sequence only once the fragment has storage.
			if (block)
			{
				long sequence = self->m_outgoing_window.newest + 1;
				sequence_window_extend(&self->m_outgoing_window, sequence);
				long index = sequence_window_index(&self->m_outgoing_window, sequence);
				s_outgoing_fragment *fragment = 0;
				if (index != NONE)
					fragment = &self->m_outgoing_fragments[index];
				memcpy(block, payload_cursor, fragment_size);
				memset(fragment, 0, sizeof(*fragment));
				fragment->flags = _outgoing_fragment_queued_flag;
				fragment->size = (byte)fragment_size;
				fragment->packet_sequence = NONE;
				if (is_last)
					fragment->flags |= _outgoing_fragment_last_flag;
				else
					fragment->flags &= ~_outgoing_fragment_last_flag;
				fragment->bit_count = (word)fragment_bits;
				fragment->data = block;
				self->m_outgoing_bytes += fragment_size;
				fragment_start_bit += k_stream_fragment_bits;
				payload_cursor += k_stream_fragment_size;
				if (is_last)
					queued_last_fragment = true;
			}
			else
				self->has_error = true;
		}
		else
			self->has_error = true;
	}
}

// Reassemble the next message and return true if the checksum, header and body pass.
// An incomplete message stays queued and returns false. A failed check consumes the message,
// sets the stream error and returns false. The body decoder may leave unread bits.
// @retail 0x95840
bool __stdcall message_stream_read_message(
	s_network_stream_header *header, long *message_type, long *message_size, void *message_data)
{
	c_network_message_stream *self = (c_network_message_stream *)header;
	bool result = false;
	if (sequence_window_count(&self->m_incoming_window))
	{
		// A gap before the first end marker leaves the whole message queued.
		for (long sequence = self->m_incoming_window.last_retired + 1; sequence <= self->m_incoming_window.newest; sequence++)
		{
			s_incoming_fragment *fragment = message_stream_get_fragment(self, sequence);
			if (!fragment || !(fragment->flags & _incoming_fragment_received_flag))
				break;
			if (fragment->flags & _incoming_fragment_last_flag)
				result = true;
		}

		if (result)
		{
			// Set up the decoder over the bytes following the checksum.
			s_stream_message_payload payload;
			s_bitstream stream;
			stream.mode = _bitstream_mode_none;
			stream.bit_position = 0;
			stream.checkpoint_count = 0;
			stream.error = false;
			stream.byte_alignment = k_message_byte_alignment;
			stream.data = payload.encoded_message;
			stream.size_in_bytes = sizeof(payload.encoded_message);

			// Copy through the first end marker, releasing each slot as it is consumed.
			long payload_bytes = 0;
			bool is_last = false;
			for (long sequence = self->m_incoming_window.last_retired + 1;
				!is_last && sequence <= self->m_incoming_window.newest; sequence++)
			{
				long index = sequence_window_index(&self->m_incoming_window, sequence);
				s_incoming_fragment *fragment = NULL;
				if (index != NONE)
					fragment = &self->m_incoming_fragments[index];
				long fragment_size;
				if (fragment->flags & _incoming_fragment_last_flag)
				{
					fragment_size = (fragment->bit_count + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
					is_last = true;
				}
				else
					fragment_size = k_stream_fragment_size;
				memcpy((byte *)&payload + payload_bytes, fragment->data, fragment_size);
				payload_bytes += fragment_size;
				free_block(fragment->data);
				self->m_incoming_bytes -= fragment->size;
				sequence_window_advance(&self->m_incoming_window, sequence);
			}

			// Recalculate with the checksum field set to the same starting value as on send.
			dword expected_crc = payload.crc;
			payload.crc = k_crc_initial;
			crc32_add_bytes(&payload.crc, &payload, payload_bytes);
			if (expected_crc == payload.crc)
			{
				// Validate the header before using the type to select a decoder.
				stream.data = payload.encoded_message;
				stream.size_in_bytes = payload_bytes - (long)sizeof(payload.crc);
				stream.mode = _bitstream_mode_reading;
				stream_begin_payload(&stream);
				c_network_message_type_table *types = self->codec_table;
				if (network_message_read_header(&stream, message_type, types, message_size))
				{
					s_message_type *type = &types->m_types[*message_type];
					memset(message_data, 0, *message_size);
					if (!type->decode(&stream, *message_size, message_data))
					{
						self->has_error = true;
						result = false;
					}
				}
				else
				{
					self->has_error = true;
					result = false;
				}
			}
			else
			{
				self->has_error = true;
				result = false;
			}
		}
	}
	return result;
}

// Writes a value in the given number of bits, as stream_write_checked does, but takes its address.
// If the value is too large, the function formats a warning and still writes the low bits.
// The volatile pointer makes the range check and the write read the value separately, as the original does.
static __forceinline void stream_write_checked_from(s_bitstream *stream, volatile long const *value, long bits)
{
	if (bits < k_stream_dword_bits)
	{
		dword checked_value = (dword)*value;
		if (checked_value >= (dword)(1 << bits))
		{
			char message[k_stream_warning_buffer_bytes];
			message[0] = 0;
			csprintf_256(message, "%u exceeds max value of %u", checked_value, 1 << bits);
		}
	}
	bitstream_write_number(stream, *value, bits);
}

// Write the packet sequence header and receipt information and always return false.
// The report names the upper bound of the receive window and gives any gaps before it.
// Until the receive window is valid, write a marker that means there is no report.
// @retail 0x95e40
bool c_network_acknowledgement_stream::write_packet(
	long packet_sequence, s_bitstream *stream, long stream_bits, long reserved_bits)
{
	// Even an unnumbered packet advertises the current send window.
	long send_sequence = m_send_window.newest;
	long send_distance = send_sequence - m_last_processed_sequence;
	stream_write_bit(stream, packet_sequence != NONE);
	stream_write_checked(stream, send_sequence & (k_packet_sequence_count - 1), k_packet_sequence_bits);
	stream_write_checked(stream, send_distance, k_packet_distance_bits);
	if (!send_distance)
		is_send_window_clear = true;

	// A report names the receive window's upper bound and counts gaps backwards from its predecessor.
	advance_receive_window();
	if (m_receive_window.valid)
	{
		// The peer can advance this bound past missing packets. The next two bits give the gap format.
		long ack_cursor = m_receive_window.newest;
		long ack_low_bits = ack_cursor & (k_packet_sequence_count - 1);
		--ack_cursor;
		stream_write_checked(stream, ack_low_bits, k_packet_sequence_bits);
		last_ack_sent = m_receive_window.newest;

		// With no gaps, echo whether the peer last reported that it had processed all its sends.
		if (!sequence_window_count(&m_receive_window))
		{
			// No gaps.
			stream_write_bit(stream, false);
			stream_write_bit(stream, false);
			bitstream_write_flag(stream, peer_has_processed_all_sends);
		}
		else if (sequence_window_count(&m_receive_window) <= k_gap_mask_bits + 1)
		{
			// The first gap's offset is saved separately so a lone gap can be sent without the mask.
			long cursor = ack_cursor;
			dword missing_mask;
			// Volatile keeps the separate reads for the range check and the write.
			volatile long first_gap;
			bool multiple_gaps = false;
			first_gap = NONE;
			missing_mask = 0;
			long gap_offset = 0;
			for (; cursor > m_receive_window.last_retired; cursor--, gap_offset++)
			{
				long receive_slot = sequence_window_index(&m_receive_window, cursor);
				word *receipt = 0;
				if (receive_slot != NONE)
					receipt = &m_receipts[receive_slot];
				if (!(*receipt & k_packet_received_flag))
				{
					missing_mask |= 1 << gap_offset;
					if (first_gap == NONE)
						first_gap = gap_offset;
					else
						multiple_gaps = true;
				}
			}

			// A single gap takes only its position. Several gaps need the whole mask.
			if (multiple_gaps)
			{
				stream_write_bit(stream, true);
				stream_write_bit(stream, false);
				for (long mask_bit = 0; mask_bit < k_gap_mask_bits; mask_bit++)
					stream_write_bit(stream, (missing_mask & (1UL << mask_bit)) != 0);
			}
			else
			{
				stream_write_bit(stream, false);
				stream_write_bit(stream, true);
				stream_write_checked_from(stream, &first_gap, k_gap_place_bits);
			}
		}
		else
		{
			// Longer reports give the length followed by one bit for each earlier packet.
			stream_write_bit(stream, true);
			stream_write_bit(stream, true);
			stream_write_bit(stream, false);
			stream_write_checked(stream, sequence_window_count(&m_receive_window) - 1, k_long_gap_mask_length_bits);
			for (; ack_cursor > m_receive_window.last_retired; ack_cursor--)
			{
				long place_in_window = sequence_window_index(&m_receive_window, ack_cursor);
				word *receipt = 0;
				if (place_in_window != NONE)
					receipt = &m_receipts[place_in_window];
				stream_write_bit(stream, !(*receipt & k_packet_received_flag));
			}
		}
	}
	else
	{
		// While the receive window is invalid, three set bits mean there is no report.
		stream_write_checked(stream, 0, k_packet_sequence_bits);
		stream_write_bit(stream, true);
		stream_write_bit(stream, true);
		stream_write_bit(stream, true);
	}
	return false;
}
