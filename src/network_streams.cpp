// @flags /O2 /Ob1 /arch:SSE /Gr
/* A connection numbers packets so the two machines can report which ones arrived.
   The reliable stream tracks acknowledgements and timeouts. The unreliable stream
   uses those reports to resend missing fragments and rebuild messages in order. */

#include "base_definitions.h"
#include "globals.h"
#include "link_connection.h"
#include "network_configuration_records.h"
#include "bitstream.h"
#include "network_message_types.h"
#include "network_streams.h"
#include <xtl.h>
#include <stdlib.h>
#include <string.h>

static inline long sequence_window_count(s_sequence_window const *window)
{
	return window->newest - window->oldest;
}

static inline long sequence_window_first(s_sequence_window const *window)
{
	return window->count == 0 ? NONE : window->head;
}

static inline long sequence_window_index(s_sequence_window const *window, long sequence)
{
	long index = NONE;
	if (sequence > window->oldest && sequence <= window->newest)
	{
		long offset = sequence - window->oldest - 1;
		index = (offset + sequence_window_first(window)) % window->capacity;
	}
	return index;
}

static inline void sequence_window_reset(s_sequence_window *window, long sequence)
{
	window->newest = sequence;
	window->oldest = sequence;
	window->head = 0;
	window->count = 0;
}

static inline void sequence_window_initialize(s_sequence_window *window, long sequence)
{
	sequence_window_reset(window, sequence);
	window->valid = true;
}

static inline void sequence_window_extend(s_sequence_window *window, long sequence)
{
	if (sequence > window->newest)
	{
		window->count += sequence - window->newest;
		window->newest = sequence;
	}
}

static inline void sequence_window_advance(s_sequence_window *window, long sequence)
{
	long advance = sequence - window->oldest;
	if (advance > 0)
	{
		if (window->count >= advance)
		{
			window->head = (window->head + advance) % window->size;
			window->count -= advance;
		}
		window->oldest = sequence;
	}
}

// An active stream error asks the connection to close. Reason 11 identifies the reliable stream
// and reason 12 identifies the unreliable stream.
// @retail 0x81410
bool c_network_reliable_stream::v1(long *reason)
{
	bool result = false;
	if (m_active && has_error)
	{
		result = true;
		if (reason)
			*reason = 11;
	}
	return result;
}

// @retail 0x814c0
bool c_network_unreliable_stream::v1(long *reason)
{
	bool result = false;
	if (m_active && has_error)
	{
		result = true;
		if (reason)
			*reason = 12;
	}
	return result;
}

static inline dword network_time_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

static __forceinline void network_heap_release_block(s_allocator_globals *heap, void *block)
{
	c_allocator *heap_allocator = heap->allocator;
	heap_allocator->release(block, NONE);
	if (block)
		heap->count--;
}

/* The unused block query before release matches the original's code. */
static inline void free_block(void *block)
{
	long info;
	if (!g_network_heap.allocator->allocator->get_info(block, &info))
		info = NONE;
	network_heap_release_block(g_network_heap.allocator, block);
}

static __forceinline void network_heap_release_block_and_get_heap(s_allocator_globals *heap, void *block, s_allocator_globals **owner)
{
	c_allocator *heap_allocator = heap->allocator;
	*owner = heap;
	heap_allocator->release(block, NONE);
	if (block)
		(*owner)->count--;
}

static __forceinline void sequence_window_restart(s_sequence_window *window)
{
	window->newest = 0;
	window->oldest = 0;
	window->head = 0;
	window->count = 0;
	window->valid = true;
}

// Reset releases both the outgoing queue and any fragments waiting for the rest of a message.
// @retail 0x94bf0
void unreliable_stream_reset(s_network_stream_header *header)
{
	c_network_unreliable_stream *stream = (c_network_unreliable_stream *)header;
	if (stream->m_active)
	{
		if (sequence_window_count(&stream->m_message_window))
		{
			for (long sequence = stream->m_message_window.oldest + 1; sequence <= stream->m_message_window.newest; sequence++)
			{
				s_stream_message *message;
				long index = sequence_window_index(&stream->m_message_window, sequence);
				message = 0;
				if (index != NONE)
					message = &stream->m_messages[index];
				stream->m_message_bytes -= message->size;
				void *block = message->data;
				{
					long info;
					if (!g_network_heap.allocator->allocator->get_info(block, &info))
						info = NONE;
				}
				network_heap_release_block(g_network_heap.allocator, block);
				message->data = 0;
			}
		}
		if (sequence_window_count(&stream->m_fragment_window))
		{
			for (long work = stream->m_fragment_window.oldest + 1; work <= stream->m_fragment_window.newest; work++)
			{
				s_stream_fragment *fragment;
				long index = sequence_window_index(&stream->m_fragment_window, work);
				fragment = 0;
				if (index != NONE)
					fragment = &stream->m_fragments[index];
				if (fragment->data)
				{
					stream->m_fragment_bytes -= fragment->size;
					void *block = fragment->data;
					long block_info;
					if (!g_network_heap.allocator->allocator->get_info(block, &block_info))
						block_info = NONE;
					network_heap_release_block(g_network_heap.allocator, block);
					fragment->data = 0;
				}
			}
		}
	}
	stream->has_error = false;
	sequence_window_restart(&stream->m_message_window);
	sequence_window_restart(&stream->m_fragment_window);
	stream->m_message_bytes = 0;
	stream->m_fragment_bytes = 0;
}

// Queued fragments need a numbered packet so the stream can track their delivery.
// @retail 0x94df0
bool c_network_unreliable_stream::v2(bool *pending)
{
	bool result = false;
	if (sequence_window_count(&m_message_window))
	{
		for (long sequence = m_message_window.oldest + 1; sequence <= m_message_window.newest; sequence++)
		{
			s_stream_message *message;
			long index = sequence_window_index(&m_message_window, sequence);
			message = 0;
			if (index != NONE)
				message = &m_messages[index];
			if (message->flags & 4)
			{
				result = true;
				break;
			}
		}
	}
	if (result)
		*pending = true;
	return result;
}

// Even an empty fragment list needs two bits for its end marker.
// @retail 0x94e80
long c_network_unreliable_stream::v3(long a, long b)
{
	return 2;
}

// @retail 0x95b70
inline s_stream_fragment *unreliable_stream_get_fragment(c_network_unreliable_stream *stream, long sequence)
{
	s_stream_fragment *result;
	long index = sequence_window_index(&stream->m_fragment_window, sequence);
	result = 0;
	if (index != NONE)
		result = &stream->m_fragments[index];
	return result;
}

void *network_heap_allocate(long size);

// Out-of-order fragments leave gaps in the window. Duplicates have no effect.
// The caller passes the final fragment flag in reliable and the bit count in identifier.
// @retail 0x95bc0
bool unreliable_stream_add_fragment(c_network_unreliable_stream *stream, long sequence, bool reliable, word identifier, void const *data, long size)
{
	if (sequence <= stream->m_fragment_window.oldest)
		return true;
	while (stream->m_fragment_window.newest < sequence &&
		sequence_window_count(&stream->m_fragment_window) < stream->m_fragment_window.capacity)
	{
		long next = stream->m_fragment_window.newest + 1;
		sequence_window_extend(&stream->m_fragment_window, next);
		s_stream_fragment *fragment;
		long index = sequence_window_index(&stream->m_fragment_window, next);
		fragment = 0;
		if (index != NONE)
			fragment = &stream->m_fragments[index];
		memset(fragment, 0, sizeof(*fragment));
	}
	s_stream_fragment *fragment = unreliable_stream_get_fragment(stream, sequence);
	if (fragment)
	{
		if (!(fragment->flags & 1))
		{
			void *block = network_heap_allocate(size);
			if (!block)
				return false;
			fragment->flags |= 1;
			if (reliable)
				fragment->flags |= 2;
			else
				fragment->flags &= ~2;
			fragment->data = block;
			fragment->bit_count = identifier;
			fragment->size = (byte)size;
			memcpy(block, data, size);
			stream->m_fragment_bytes += size;
		}
		return true;
	}
	return false;
}

// A numbered packet carries as many queued fragments as fit before the other clients' reserved bits.
// A true result means a fragment had to be put back. If even the first one fails, the stream has an error.
// @retail 0x94e90
bool c_network_unreliable_stream::v4(long identifier, s_bitstream *stream, long unused, long reserved_bits)
{
	bool result = false;
	if (identifier != NONE)
	{
		if (sequence_window_count(&m_message_window))
		{
			long previous = NONE;
			for (long sequence = m_message_window.oldest + 1; sequence <= m_message_window.newest; sequence++)
			{
				long index = sequence_window_index(&m_message_window, sequence);
				s_stream_message *message = 0;
				if (index != NONE)
					message = &m_messages[index];
				if (message->flags & 4)
				{
					long delta = sequence - previous;
					stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
					stream->checkpoint_count++;
					// A step of up to 16 fits in a relative code.
					if (previous != NONE && delta <= 16)
					{
						if (delta == 1)
						{
							stream_write_bit(stream, true);
							stream_write_bit(stream, true);
						}
						else
						{
							stream_write_bit(stream, true);
							stream_write_bit(stream, false);
							stream_write_checked(stream, delta - 1, 4);
						}
					}
					else
					{
						stream_write_bit(stream, false);
						stream_write_bit(stream, true);
						stream_write_checked(stream, sequence & 0x3ff, 10);
					}
					if (message->flags & 8)
					{
						stream_write_bit(stream, true);
						stream_write_checked(stream, message->bit_count - 1, 8);
					}
					else
						stream_write_bit(stream, false);
					bitstream_write_buffer(stream, message->data, message->bit_count);
					if ((stream->size_in_bytes << 3) - stream->bit_position < reserved_bits + 2)
					{
						if (previous == NONE)
							has_error = true;
						result = true;
						stream->bitstream_pop_saved_position(true);
						break;
					}
					stream->checkpoint_count--;
					message->flags = (message->flags & ~4) | 2;
					message->packet_sequence = identifier;
					previous = sequence;
				}
			}
		}
		stream_write_bit(stream, false);
		stream_write_bit(stream, false);
	}
	return result;
}

// The first fragment gives a ten-bit sequence number. Later fragments can refer to the previous one.
// A pair of zero bits ends the list. Mode 4 reads the list without storing fragments.
// @retail 0x951c0
long c_network_unreliable_stream::v5(long const *identifier, s_bitstream *stream)
{
	long return_value = 0;
	long result = return_value;
	long previous = NONE;
	if (*identifier != NONE)
	{
		for (;;)
		{
			long capacity = stream->size_in_bytes;
			capacity <<= 3;
			long position = stream->bit_position;
			bool relative = false;
			if (position <= capacity)
				relative = (stream->data[position / 8] & (1 << (position % 8))) != 0;
			stream->bit_position = position + 1;
			long next_position = stream->bit_position;
			bool next = false;
			if (next_position <= capacity)
				next = (stream->data[next_position / 8] & (1 << (next_position % 8))) != 0;
			stream->bit_position = next_position + 1;
			long sequence = NONE;
			if (!relative)
			{
				if (!next)
					break;
				long value = bitstream_read_number(stream, 10);
				if (stream->mode != 4)
				{
					long delta = value - (m_fragment_window.newest & 0x3ff);
					if (delta > 0x200)
						delta -= 0x400;
					else if (delta <= -0x200)
						delta += 0x400;
					sequence = delta + m_fragment_window.newest;
					// Allow up to 384 places on either side of the window.
					if (sequence - m_fragment_window.newest > 0x180 || m_fragment_window.oldest - sequence > 0x180)
					{
						result = 2;
						break;
					}
				}
			}
			else if (!next)
			{
				long delta = bitstream_read_number(stream, 4);
				if (stream->mode != 4)
				{
					if (previous == NONE)
					{
						result = 3;
						break;
					}
					sequence = delta + previous + 1;
				}
			}
			else if (stream->mode != 4)
			{
				if (previous == NONE)
				{
					result = 3;
					break;
				}
				sequence = previous + 1;
			}
			previous = sequence;
			long partial_capacity = stream->size_in_bytes;
			partial_capacity <<= 3;
			long partial_position = stream->bit_position;
			bool partial = false;
			if (partial_position <= partial_capacity)
				partial = (stream->data[partial_position / 8] & (1 << (partial_position % 8))) != 0;
			stream->bit_position = partial_position + 1;
			long bits;
			long size;
			if (partial)
			{
				bits = bitstream_read_number(stream, 8) + 1;
				size = (bits + 7) / 8;
			}
			else
			{
				bits = 256;
				size = 32;
			}
			byte data[32];
			bitstream_read_buffer(stream, data, bits);
			if (stream->mode != 4 && !unreliable_stream_add_fragment(this, sequence, partial, (word)bits, data, size))
			{
				result = 2;
				break;
			}
		}
		return_value = result;
	}
	return return_value;
}

// The low eight bits of the scaled clock seed the send window. The receive window stays invalid
// until a packet from the peer establishes its starting sequence.
// @retail 0x95cf0
void reliable_stream_reset(s_network_stream_header *header)
{
	c_network_reliable_stream *stream = (c_network_reliable_stream *)header;
	stream->has_error = false;
	long sequence = (dword)(g_network_configuration.sequence_clock_rate * network_time_now()) / 1000 & 0xff;
	// The order of these writes matches the original's code.
	*(volatile long *)&stream->m_message_window.newest = sequence;
	*(volatile long *)&stream->m_message_window.oldest = sequence;
	*(volatile long *)&stream->m_message_window.head = 0;
	stream->m_message_window.count = 0;
	stream->m_message_window.valid = true;
	sequence_window_reset(&stream->m_acknowledgement_window, 0);
	*(volatile bool *)&stream->m_acknowledgement_window.valid = false;
	*(volatile long *)&stream->m_next_sequence = sequence;
	stream->m_bytes = 0;
	stream->last_ack_sent = 0;
	stream->peer_window_base = 0;
	stream->m_unknown95c = 0;
	stream->m_unknown960 = 0;
	stream->m_unknown964 = 0;
	stream->is_peer_window_empty = false;
	stream->m_last_sequence = sequence - 1;
	stream->is_send_window_clear = true;
	stream->m_round_trip_minimum = g_network_configuration.initial_minimum_reply_time;
	stream->m_round_trip_average = g_network_configuration.initial_average_reply_time;
	stream->m_round_trip_deviation = g_network_configuration.initial_reply_deviation_time;
	stream->m_timeout = g_network_configuration.initial_retransmission_time;
	stream->m_backoff = 0;
}

// Acknowledgements alone can trigger a packet without requesting a new sequence number.
// @retail 0x95dc0
bool c_network_reliable_stream::v2(bool *pending)
{
	bool result = false;
	if (m_acknowledgement_window.valid &&
		(last_ack_sent < m_acknowledgement_window.newest || peer_window_base < m_acknowledgement_window.newest))
	{
		result = true;
	}
	if (!is_send_window_clear)
		result = true;
	return result;
}

// The window advances past received packets until it reaches the first gap.
// @retail 0x96c50
void c_network_reliable_stream::advance_acknowledgements()
{
	if (m_acknowledgement_window.valid && sequence_window_count(&m_acknowledgement_window))
	{
		do
		{
			long sequence = m_acknowledgement_window.oldest + 1;
			word *acknowledgement;
			long index = sequence_window_index(&m_acknowledgement_window, sequence);
			acknowledgement = 0;
			if (index != NONE)
				acknowledgement = &m_acknowledgements[index];
			if (!(*acknowledgement & 1))
				break;
			sequence_window_advance(&m_acknowledgement_window, sequence);
		}
		while (sequence_window_count(&m_acknowledgement_window));
	}
}

// The connection uses this bit count to reserve space for the packet header.
// A window of up to nine packets needs at most eight bits to mark gaps before the newest packet.
// The actual header length varies with the gap format and includes an eight-bit acknowledgement number.
// @retail 0x95df0
long c_network_reliable_stream::v3(long a, long b)
{
	advance_acknowledgements();
	if (m_acknowledgement_window.valid)
	{
		if (!sequence_window_count(&m_acknowledgement_window))
			return 0x12;
		if (sequence_window_count(&m_acknowledgement_window) <= 9)
			return 0x1a;
		return sequence_window_count(&m_acknowledgement_window) + 0x19;
	}
	return 0x13;
}

// @retail 0x966d0
inline s_reliable_message *reliable_stream_get_message(c_network_reliable_stream *stream, long sequence)
{
	s_reliable_message *result;
	long index = sequence_window_index(&stream->m_message_window, sequence);
	result = 0;
	if (index != NONE)
		result = &stream->m_messages[index];
	return result;
}

// @retail 0x96810
void reliable_stream_set_message_size(c_network_reliable_stream *stream, long sequence, long size)
{
	s_reliable_message *message;
	long index = sequence_window_index(&stream->m_message_window, sequence);
	message = 0;
	if (index != NONE)
		message = &stream->m_messages[index];
	message->size = size;
	stream->m_bytes += size;
}

// Expand the peer's eight-bit sequence around the newest received packet. The distance tells
// how far back the peer still tracks delivery, even when this packet carries no new sequence.
// @retail 0x96710
long c_network_reliable_stream::read_acknowledgement(long *message_sequence, long sequence, bool valid, long distance)
{
	long const *peer_distance = &distance;
	if (!m_acknowledgement_window.valid)
	{
		sequence_window_initialize(&m_acknowledgement_window, sequence - 1);
	}
	long newest = m_acknowledgement_window.newest;
	long delta = sequence - (newest & 0xff);
	if (delta > 0x80)
		delta -= 0x100;
	else if (delta <= -0x80)
		delta += 0x100;
	long acknowledged = m_acknowledgement_window.newest + delta;
	if (valid)
		*message_sequence = acknowledged;
	else
		*message_sequence = NONE;
	is_peer_window_empty = *peer_distance == 0;
	long oldest = acknowledged - *peer_distance;
	peer_window_base = oldest > peer_window_base ? oldest : peer_window_base;
	if (m_acknowledgement_window.newest <= oldest)
	{
		sequence_window_initialize(&m_acknowledgement_window, oldest);
	}
	else
	{
		while (m_acknowledgement_window.oldest < oldest)
			sequence_window_advance(&m_acknowledgement_window, m_acknowledgement_window.oldest + 1);
	}
	if (acknowledged <= m_acknowledgement_window.oldest)
	{
		if (acknowledged != m_acknowledgement_window.oldest || valid)
			return 2;
	}
	return 0;
}

// Leave skipped packets unmarked so the next acknowledgement reports them as missing.
// A packet that arrives out of order fills its own gap.
// @retail 0x96860
void c_network_reliable_stream::mark_received(long sequence)
{
	if (sequence != NONE)
	{
		while (sequence > m_acknowledgement_window.newest)
		{
			sequence_window_extend(&m_acknowledgement_window, m_acknowledgement_window.newest + 1);
			word *acknowledgement;
			long index = sequence_window_index(&m_acknowledgement_window, m_acknowledgement_window.newest);
			acknowledgement = 0;
			if (index != NONE)
				acknowledgement = &m_acknowledgements[index];
			*acknowledgement = 0;
		}
		word *acknowledgement;
		long index = sequence_window_index(&m_acknowledgement_window, sequence);
		acknowledgement = 0;
		if (index != NONE)
			acknowledgement = &m_acknowledgements[index];
		if (!(*acknowledgement & 1))
			*acknowledgement |= 1;
	}
}

// The peer acknowledges the newest packet explicitly. Set bits mark missing packets,
// starting with the packet immediately before it. Each new receipt supplies a round trip time.
// @retail 0x96910
long c_network_reliable_stream::apply_acknowledgements(long sequence, long bit_count, dword const *bits, bool complete)
{
	long result = 0;
	long delta = (m_message_window.newest & 0xff) - sequence;
	if (delta < 0)
		delta += 0x100;
	long acknowledged = m_message_window.newest - delta;
	s_reliable_message *message = reliable_stream_get_message(this, acknowledged);
	long previous;
	if (message)
		previous = acknowledged - message->distance;
	else
		previous = m_next_sequence;
	is_send_window_clear = false;
	if (acknowledged <= m_message_window.oldest)
	{
		if (acknowledged < m_message_window.oldest - g_network_configuration.stale_ack_tolerance)
			result = 2;
	}
	else
	{
		long newest_bit = acknowledged - 1;
		for (long current = acknowledged; current > m_message_window.oldest; current--)
		{
			long bit = newest_bit - current;
			s_reliable_message *entry = reliable_stream_get_message(this, current);
			if (!(entry->flags & 1))
			{
				bool delivered;
				if (current == acknowledged)
					delivered = true;
				else if (bit < bit_count)
					delivered = (bits[bit >> 5] & (1 << (bit & 31))) == 0;
				else
				{
					delivered = true;
					if (current <= m_next_sequence && current <= previous)
						delivered = false;
				}
				if (delivered)
				{
					long start = entry->time;
					entry->flags |= 1;
					long type;
					if (entry->flags & 8)
						type = 5;
					else
						type = 4;
					entry->elapsed_time = network_time_now() - start;
					update_round_trip(type, entry->elapsed_time, current, network_time_now());
				}
			}
		}
	}
	if (acknowledged == m_message_window.newest && m_next_sequence == m_message_window.newest && complete)
		is_send_window_clear = true;
	return result;
}

// Read the peer's sequence for the other packet readers, then apply its report on outgoing packets.
// Mode 4 consumes the fields without moving either window.
// @retail 0x96360
long c_network_reliable_stream::v5(long const *identifier, s_bitstream *stream)
{
	long *sequence_out = (long *)identifier;
	long result = 0;
	if (v1(0))
		return 2;
	bool has_sequence = bitstream_read_flag(stream);
	long peer_sequence = bitstream_read_number(stream, 8);
	long distance = bitstream_read_number(stream, 7);
	if (stream->mode == 4)
		*sequence_out = has_sequence ? m_message_window.newest : NONE;
	else
	{
		result = read_acknowledgement(sequence_out, peer_sequence, has_sequence, distance);
		if (result)
			return result;
	}
	long ack_sequence = bitstream_read_number(stream, 8);
	bool complete = false;
	// In transmission order, 00 means no gaps, 10 gives an eight-bit mask and 01 gives one gap.
	// After 11, a clear bit introduces a longer mask and a set bit means there is no report.
	bool format_low = bitstream_read_flag(stream);
	bool format_high = bitstream_read_flag(stream);
	dword missing_bits[4];
	memset(missing_bits, 0, sizeof(missing_bits));
	long bit_count;
	if (!format_low && !format_high)
	{
		bit_count = 0;
		complete = bitstream_read_flag(stream);
	}
	else if (format_low && !format_high)
	{
		bit_count = 0;
		for (long bit_index = 0; bit_index < 8; bit_index++)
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
		long bit_index = bitstream_read_number(stream, 3);
		missing_bits[0] |= 1 << bit_index;
		bit_count = bit_index + 1;
	}
	else
	{
		if (bitstream_read_flag(stream))
			return result;
		bit_count = bitstream_read_number(stream, 7);
		for (long bit_index = 0; bit_index < bit_count; bit_index++)
		{
			if (bitstream_read_flag(stream))
				missing_bits[bit_index >> 5] |= 1 << (bit_index & 31);
			else
				missing_bits[bit_index >> 5] &= ~(1 << (bit_index & 31));
		}
	}
	if (stream->mode != 4)
		return apply_acknowledgements(ack_sequence, bit_count, missing_bits, complete);
	return result;
}

// The timeout follows the average round trip time plus a margin for variation, all in milliseconds.
// Losses increase the extra wait and acknowledgements reduce it.
// @retail 0x96d80
void c_network_reliable_stream::update_round_trip(long type, long round_trip_time, long sequence, long time)
{
	if (type == 1 || type == 4 || type == 5)
	{
		m_unknown95c = time;
		m_unknown960 = round_trip_time;
		m_unknown964 = sequence;
		m_last_sequence = sequence > m_last_sequence ? sequence : m_last_sequence;
		m_round_trip_minimum = m_round_trip_minimum > round_trip_time ? round_trip_time : m_round_trip_minimum;
		long average = m_round_trip_average;
		long error = round_trip_time - average;
		m_round_trip_average = (error >> g_network_configuration.rtt_average_shift) + average;
		m_round_trip_deviation = ((abs(error) - m_round_trip_deviation) >> g_network_configuration.rtt_deviation_shift) + m_round_trip_deviation;
		long variance = m_round_trip_deviation * g_network_configuration.rtt_deviation_multiplier;
		m_timeout = (variance <= g_network_configuration.minimum_timeout_margin_time ? g_network_configuration.minimum_timeout_margin_time : variance) + m_round_trip_average;
		m_timeout = m_timeout <= g_network_configuration.minimum_retransmission_time ? g_network_configuration.minimum_retransmission_time : m_timeout;
		m_backoff -= g_network_configuration.backoff_decrease_time;
		m_backoff = m_backoff <= 0 ? 0 : m_backoff;
	}
	else if (type == 3)
	{
		m_backoff += g_network_configuration.backoff_increase_time;
		m_backoff = m_backoff > g_network_configuration.maximum_backoff_time ? g_network_configuration.maximum_backoff_time : m_backoff;
	}
}

// The next packet in send order counts as lost on timeout or when an acknowledgement is far enough
// ahead of it. Reporting the outcome removes the packet's bytes from the outstanding total.
// @retail 0x96b00
bool c_network_reliable_stream::get_next_send(long *type, long *sequence, long *size, long *time)
{
	long *const *type_reference = &type;
	long next = m_next_sequence + 1;
	s_reliable_message *message;
	long index = sequence_window_index(&m_message_window, next);
	message = 0;
	if (index != NONE)
		message = &m_messages[index];
	bool result = false;
	if (message)
	{
		word flags = message->flags;
		if (flags & 1)
		{
			**type_reference = (flags & 2) ? 2 : 1;
			*sequence = next;
			*size = message->size;
			*time = message->elapsed_time;
			message->flags |= 4;
		}
		else
		{
			long send_time = message->time;
			long elapsed = network_time_now() - send_time;
			if (elapsed >= m_timeout + m_backoff || m_last_sequence - next >= g_network_configuration.loss_sequence_gap)
			{
				message->elapsed_time = elapsed;
				**type_reference = 3;
				*sequence = next;
				*size = message->size;
				*time = message->elapsed_time;
				message->flags |= 8;
				network_time_now();
				m_backoff += g_network_configuration.backoff_increase_time;
				m_backoff = m_backoff > g_network_configuration.maximum_backoff_time ? g_network_configuration.maximum_backoff_time : m_backoff;
			}
		}
		word pending_flags = message->flags;
		if (pending_flags & 0xc)
		{
			result = true;
			pending_flags |= 0x10;
			message->flags = pending_flags;
			long remaining_bytes = m_bytes;
			m_next_sequence = next;
			remaining_bytes -= message->size;
			m_bytes = remaining_bytes;
		}
	}
	return result;
}

/* The connection gets event 1 for delivery in order or 3 for loss. While a packet is pending,
   a later delivery can be reported early as event 4. It then produces event 2 on its turn.
   The scan for early deliveries skips the newest packet. */
// @retail 0x965e0
long c_network_reliable_stream::get_next_event(long *sequence, long *size, long *time)
{
	long type = 0;
	bool sent = get_next_send(&type, sequence, size, time);
	long result = type;
	if (!sent && sequence_window_count(&m_message_window))
	{
		// The repeated assignment matches the original's code.
		result = type;
		for (long next = m_next_sequence + 1; next < m_message_window.newest; next++)
		{
			s_reliable_message *message = reliable_stream_get_message(this, next);
			word flags = message->flags;
			if ((flags & 1) && !(flags & 2))
			{
				result = 4;
				*sequence = next;
				*size = message->size;
				*time = message->elapsed_time;
				message->flags |= 2;
				break;
			}
		}
	}
	return result;
}

bool __stdcall reliable_stream_retire_oldest(c_network_reliable_stream *stream, bool force, long *type, long *sequence);

// A new packet must stay within the send window and fit its distance in seven bits.
// The stream reports an error if retiring the oldest entry cannot make enough room.
// @retail 0x96510
long c_network_reliable_stream::allocate_sequence(long time)
{
	long sequence = NONE;
	if (!v1(0))
	{
		if (sequence_window_count(&m_message_window) >= m_message_window.capacity)
		{
			long type;
			long dropped;
			reliable_stream_retire_oldest(this, true, &type, &dropped);
		}
		long newest = m_message_window.newest;
		if (m_last_sequence - newest + 0x80 > 0 &&
			newest - m_message_window.oldest < m_message_window.capacity &&
			newest - m_next_sequence + 1 < 0x80)
		{
			sequence = newest + 1;
			sequence_window_extend(&m_message_window, sequence);
			long distance = sequence - m_next_sequence;
			is_send_window_clear = false;
			s_reliable_message *message = reliable_stream_get_message(this, sequence);
			memset(message, 0, sizeof(*message));
			message->distance = (word)distance;
			message->time = time;
			message->elapsed_time = NONE;
		}
		else
		{
			has_error = true;
		}
	}
	return sequence;
}

void sequence_window_advance_to(s_sequence_window *window, long sequence);
long network_clock_elapsed(long time);

static __forceinline bool reliable_stream_can_retire_oldest(c_network_reliable_stream *stream, bool force, long *oldest)
{
	bool result = false;
	if (sequence_window_count(&stream->m_message_window))
	{
		long first = stream->m_message_window.oldest + 1;
		if (first <= stream->m_next_sequence)
		{
			s_reliable_message *message = reliable_stream_get_message(stream, first);
			word flags = message->flags;
			if ((flags & 4) || force || (flags & 1) ||
				network_clock_elapsed(message->time) >= stream->m_timeout + g_network_configuration.extra_message_retention_time)
			{
				*oldest = first;
				result = true;
			}
		}
	}
	return result;
}

// A lost packet can retire on a late acknowledgement or once its age reaches the current timeout
// plus the extra retention time.
// Forced retirement skips the wait but still requires the connection to have processed the packet.
// @retail 0x96ce0
bool __stdcall reliable_stream_retire_oldest(c_network_reliable_stream *stream, bool force, long *type, long *sequence)
{
	c_network_reliable_stream *const *stream_reference = &stream;
	long *volatile *type_reference = &type;
	bool result = false;
	**type_reference = 0;
	s_sequence_window *window = &(*stream_reference)->m_message_window;
	long oldest;
	if (reliable_stream_can_retire_oldest(stream, force, &oldest))
	{
		**type_reference = 6;
		result = true;
		*sequence = oldest;
		sequence_window_advance_to(window, oldest);
	}
	return result;
}

// A packet's outcome applies to every fragment it carried. Lost fragments go back on the queue.
// Delivered fragments are freed in order so a gap keeps its place in the window.
// @retail 0x95410
void c_network_unreliable_stream::v7(long identifier, bool delivered)
{
	s_stream_message *message;
	if (sequence_window_count(&m_message_window))
	{
		for (long sequence = m_message_window.oldest + 1; sequence <= m_message_window.newest; sequence++)
		{
			long index = sequence_window_index(&m_message_window, sequence);
			message = 0;
			if (index != NONE)
				message = &m_messages[index];
			if (message->packet_sequence == identifier)
			{
				message->packet_sequence = NONE;
				if (delivered)
					message->flags |= 1;
				else
					message->flags |= 4;
			}
		}
	}
	while (sequence_window_count(&m_message_window))
	{
		long sequence = m_message_window.oldest + 1;
		long index = sequence_window_index(&m_message_window, sequence);
		message = 0;
		if (index != NONE)
			message = &m_messages[index];
		if (!(message->flags & 1))
			break;
		m_message_bytes -= message->size;
		void *data = message->data;
		long info;
		if (!g_network_heap.allocator->allocator->get_info(data, &info))
			info = NONE;
		network_heap_release_block(g_network_heap.allocator, data);
		message->data = 0;
		sequence_window_advance(&m_message_window, sequence);
	}
}

void network_message_write_header(s_bitstream *stream, long type, long size);
void crc32_add_bytes(dword *crc_reference, void const *buffer, long buffer_size);

// A reserved marker in the first 32 bits signals an error. Otherwise decoding starts at bit zero.
static inline void stream_begin_payload(s_bitstream *stream)
{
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
		if (bitstream_read_number(stream, 32) == 0x64656267)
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
	stream->byte_alignment = 1;
	stream->mode = 1;
	memset(stream->data, 0, stream->size_in_bytes);
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	long stream_mode = stream->mode;
	if (stream_mode == 1)
	{
		stream->discarded_bit_count = 0;
		stream->rollback_count = 0;
	}
	else if (stream_mode == 3 || stream_mode == 4)
	{
		if (bitstream_read_number(stream, 32) == 0x64656267)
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
// @retail 0x95580
void __stdcall unreliable_stream_queue_message(void *header, long message_type, long message_size, void const *message_data)
{
	struct
	{
		dword crc;
		byte data[0xffff];
	} payload;
	s_bitstream stream;
	stream_begin_writing(&stream, payload.data, sizeof(payload.data));
	c_network_unreliable_stream *self = (c_network_unreliable_stream *)header;
	c_network_message_type_table *types = (c_network_message_type_table *)self->codec_table;
	network_message_write_header(&stream, message_type, message_size);
	types->m_types[message_type].encode(&stream, message_size, (void *)message_data);
	long bits = stream.bit_position + 32;
	long bytes = (bits + 7) / 8;
	stream.size_in_bytes = (stream.bit_position + 7) / 8;
	long remainder = stream.size_in_bytes % stream.byte_alignment;
	if (remainder)
		stream.size_in_bytes += stream.byte_alignment - remainder;
	stream.mode = 2;
	// Both ends include the checksum field in the calculation with all its bits set.
	payload.crc = NONE;
	crc32_add_bytes(&payload.crc, &payload, bytes);
	byte const *data = (byte const *)&payload;
	long sent_bits = 0;
	bool done = false;
	while (!done && !self->v1(0))
	{
		if (sequence_window_count(&self->m_message_window) < self->m_message_window.capacity)
		{
			long remaining_bits = bits - sent_bits;
			bool last;
			long fragment_bits;
			long size;
			if (remaining_bits <= 256)
			{
				fragment_bits = remaining_bits;
				last = true;
				size = (remaining_bits + 7) / 8;
			}
			else
			{
				last = false;
				fragment_bits = 256;
				size = 32;
			}
			s_allocator_globals *globals = g_network_heap.allocator;
			void *block = globals->allocator->allocate(size, 0, 0);
			if (!block)
			{
				globals->allocator->compact(0);
				block = globals->allocator->allocate(size, 0, 0);
			}
			if (block)
				globals->count++;
			if (block)
			{
				long sequence = self->m_message_window.newest + 1;
				sequence_window_extend(&self->m_message_window, sequence);
				long index = sequence_window_index(&self->m_message_window, sequence);
				s_stream_message *message = 0;
				if (index != NONE)
					message = &self->m_messages[index];
				memcpy(block, data, size);
				memset(message, 0, sizeof(*message));
				message->flags = 4;
				message->size = (byte)size;
				message->packet_sequence = NONE;
				if (last)
					message->flags |= 8;
				else
					message->flags &= ~8;
				message->bit_count = (word)fragment_bits;
				message->data = block;
				self->m_message_bytes += size;
				sent_bits += 256;
				data += 32;
				if (last)
					done = true;
			}
			else
				self->has_error = true;
		}
		else
			self->has_error = true;
	}
}

bool network_message_read_header(s_bitstream *stream, long *type, c_network_message_type_table const *collection, long *size);

// Wait for every fragment through the first end marker before removing any from the window.
// An incomplete message returns false. A bad checksum, header or payload also sets the stream error.
// @retail 0x95840
bool __stdcall unreliable_stream_read_message(s_network_stream_header *header, long *message_type, long *message_size, void *message_data)
{
	c_network_unreliable_stream *self = (c_network_unreliable_stream *)header;
	bool result = false;
	if (sequence_window_count(&self->m_fragment_window))
	{
		for (long sequence = self->m_fragment_window.oldest + 1; sequence <= self->m_fragment_window.newest; sequence++)
		{
			s_stream_fragment *fragment = unreliable_stream_get_fragment(self, sequence);
			if (!fragment || !(fragment->flags & 1))
				break;
			if (fragment->flags & 2)
				result = true;
		}
		if (result)
		{
			struct
			{
				dword crc;
				byte data[0xffff];
			} payload;
			s_bitstream stream;
			stream.mode = 0;
			stream.bit_position = 0;
			stream.checkpoint_count = 0;
			stream.error = false;
			stream.byte_alignment = 1;
			stream.data = payload.data;
			stream.size_in_bytes = sizeof(payload.data);
			long bytes = 0;
			bool last = false;
			for (long sequence = self->m_fragment_window.oldest + 1; !last && sequence <= self->m_fragment_window.newest; sequence++)
			{
				long index = sequence_window_index(&self->m_fragment_window, sequence);
				s_stream_fragment *fragment = NULL;
				if (index != NONE)
					fragment = &self->m_fragments[index];
				long size;
				if (fragment->flags & 2)
				{
					size = (fragment->bit_count + 7) / 8;
					last = true;
				}
				else
					size = 32;
				memcpy((byte *)&payload + bytes, fragment->data, size);
				bytes += size;
				free_block(fragment->data);
				self->m_fragment_bytes -= fragment->size;
				sequence_window_advance(&self->m_fragment_window, sequence);
			}
			dword expected = payload.crc;
			payload.crc = NONE;
			crc32_add_bytes(&payload.crc, &payload, bytes);
			if (expected == payload.crc)
			{
				stream.data = payload.data;
				stream.size_in_bytes = bytes - 4;
				stream.mode = 3;
				stream_begin_payload(&stream);
				c_network_message_type_table *types = (c_network_message_type_table *)self->codec_table;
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

void bitstream_write_flag(s_bitstream *stream, bool value);

static __forceinline void stream_write_checked_from(s_bitstream *stream, volatile long const *code, long bits)
{
	if (bits < 32)
	{
		dword checked_value = (dword)*code;
		if (checked_value >= (dword)(1 << bits))
		{
			char message[256];
			message[0] = 0;
			csprintf_256(message, "%u exceeds max value of %u", checked_value, 1 << bits);
		}
	}
	bitstream_write_number(stream, *code, bits);
}

// The header carries the latest sequence and the distance back to the last packet processed in order.
// The acknowledgement names the newest packet received and reports any gaps before it.
// @retail 0x95e40
bool c_network_reliable_stream::v4(long identifier, s_bitstream *stream, long stream_bits, long reserved_bits)
{
	long send_sequence = m_message_window.newest;
	long send_distance = send_sequence - m_next_sequence;
	stream_write_bit(stream, identifier != NONE);
	stream_write_checked(stream, send_sequence & 0xff, 8);
	stream_write_checked(stream, send_distance, 7);
	if (!send_distance)
		is_send_window_clear = true;
	advance_acknowledgements();
	if (m_acknowledgement_window.valid)
	{
		long ack_cursor = m_acknowledgement_window.newest;
		long ack_low_bits = ack_cursor & 0xff;
		--ack_cursor;
		stream_write_checked(stream, ack_low_bits, 8);
		last_ack_sent = m_acknowledgement_window.newest;
		if (!sequence_window_count(&m_acknowledgement_window))
		{
			stream_write_bit(stream, false);
			stream_write_bit(stream, false);
			bitstream_write_flag(stream, is_peer_window_empty);
		}
		else if (sequence_window_count(&m_acknowledgement_window) <= 9)
		{
			long cursor = ack_cursor;
			dword missing_mask;
			volatile long first_gap;
			bool multiple_gaps = false;
			first_gap = NONE;
			missing_mask = 0;
			long gap_offset = 0;
			for (; cursor > m_acknowledgement_window.oldest; cursor--, gap_offset++)
			{
				long mask_index = sequence_window_index(&m_acknowledgement_window, cursor);
				word *mask_entry = 0;
				if (mask_index != NONE)
					mask_entry = &m_acknowledgements[mask_index];
				if (!(*mask_entry & 1))
				{
					missing_mask |= 1 << gap_offset;
					if (first_gap == NONE)
						first_gap = gap_offset;
					else
						multiple_gaps = true;
				}
			}
			if (multiple_gaps)
			{
				stream_write_bit(stream, true);
				stream_write_bit(stream, false);
				for (long mask_bit = 0; mask_bit < 8; mask_bit++)
					stream_write_bit(stream, (missing_mask & (1UL << mask_bit)) != 0);
			}
			else
			{
				stream_write_bit(stream, false);
				stream_write_bit(stream, true);
				stream_write_checked_from(stream, &first_gap, 3);
			}
		}
		else
		{
			stream_write_bit(stream, true);
			stream_write_bit(stream, true);
			stream_write_bit(stream, false);
			stream_write_checked(stream, sequence_window_count(&m_acknowledgement_window) - 1, 7);
			for (; ack_cursor > m_acknowledgement_window.oldest; ack_cursor--)
			{
				long window_index = sequence_window_index(&m_acknowledgement_window, ack_cursor);
				word *window_entry = 0;
				if (window_index != NONE)
					window_entry = &m_acknowledgements[window_index];
				stream_write_bit(stream, !(*window_entry & 1));
			}
		}
	}
	else
	{
		stream_write_checked(stream, 0, 8);
		stream_write_bit(stream, true);
		stream_write_bit(stream, true);
		stream_write_bit(stream, true);
	}
	return false;
}
