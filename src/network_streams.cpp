// @flags /O2 /Ob1 /arch:SSE /Gr
/* NETWORK_STREAMS.CPP: the two kinds of message stream a connection owns
   (src/link_connection.cpp allocates them): the unreliable stream (0x2850
   bytes, vtable 0x450db8) and the reliable stream (0x97c bytes, vtable
   0x450dd8). Both keep their messages in windows over sequence numbers. */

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

static __forceinline void network_heap_release_block(s_allocator_globals *arg_0, void *arg_1)
{
	c_allocator *local_0 = arg_0->allocator;
	local_0->release(arg_1, NONE);
	if (arg_1)
		arg_0->count--;
}

/* the release routine retail inlines here */
static inline void free_block(void *block)
{
	long info;
	if (!g_network_heap_allocator->allocator->get_info(block, &info))
		info = NONE;
	network_heap_release_block(g_network_heap_allocator, block);
}

static __forceinline void network_heap_release_block_and_get_heap(s_allocator_globals *arg_0, void *arg_1, s_allocator_globals **arg_2)
{
	c_allocator *local_0 = arg_0->allocator;
	*arg_2 = arg_0;
	local_0->release(arg_1, NONE);
	if (arg_1)
		(*arg_2)->count--;
}

static __forceinline void sequence_window_restart(s_sequence_window *arg_0)
{
	arg_0->newest = 0;
	arg_0->oldest = 0;
	arg_0->head = 0;
	arg_0->count = 0;
	arg_0->valid = true;
}

// Frees all messages and fragments the stream holds and starts both of its windows over.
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
				void *local_2 = message->data;
				{
					long info;
					if (!g_network_heap_allocator->allocator->get_info(local_2, &info))
						info = NONE;
				}
				network_heap_release_block(g_network_heap_allocator, local_2);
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
					void *local_2 = fragment->data;
					long local_0;
					if (!g_network_heap_allocator->allocator->get_info(local_2, &local_0))
						local_0 = NONE;
					network_heap_release_block(g_network_heap_allocator, local_2);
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

// Starts the stream over at a sequence number taken from the clock, with default round trip times.
// @retail 0x95cf0
void reliable_stream_reset(s_network_stream_header *header)
{
	c_network_reliable_stream *stream = (c_network_reliable_stream *)header;
	stream->has_error = false;
	long sequence = (dword)(g_network_configuration.sequence_clock_rate * network_time_now()) / 1000 & 0xff;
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

// @retail 0x96710
long c_network_reliable_stream::read_acknowledgement(long *message_sequence, long sequence, bool valid, long distance)
{
	long const *local_0 = &distance;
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
	is_peer_window_empty = *local_0 == 0;
	long oldest = acknowledged - *local_0;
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

// Marks the messages the other side reports as received and times their round trips.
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

// @retail 0x96360
long c_network_reliable_stream::v5(long const *identifier, s_bitstream *arg_1)
{
	long *arg_0 = (long *)identifier;
	long local_0 = 0;
	if (v1(0))
		return 2;
	bool local_1 = bitstream_read_flag(arg_1);
	long local_2 = bitstream_read_number(arg_1, 8);
	long local_3 = bitstream_read_number(arg_1, 7);
	if (arg_1->mode == 4)
		*arg_0 = local_1 ? m_message_window.newest : NONE;
	else
	{
		local_0 = read_acknowledgement(arg_0, local_2, local_1, local_3);
		if (local_0)
			return local_0;
	}
	long local_4 = bitstream_read_number(arg_1, 8);
	bool local_5 = false;
	bool local_6 = bitstream_read_flag(arg_1);
	bool local_7 = bitstream_read_flag(arg_1);
	dword local_8[4];
	memset(local_8, 0, sizeof(local_8));
	long local_9;
	if (!local_6 && !local_7)
	{
		local_9 = 0;
		local_5 = bitstream_read_flag(arg_1);
	}
	else if (local_6 && !local_7)
	{
		local_9 = 0;
		for (long local_10 = 0; local_10 < 8; local_10++)
		{
			if (bitstream_read_flag(arg_1))
			{
				local_8[0] |= 1 << local_10;
				local_9 = local_10 + 1;
			}
		}
	}
	else if (!local_6 && local_7)
	{
		long local_10 = bitstream_read_number(arg_1, 3);
		local_8[0] |= 1 << local_10;
		local_9 = local_10 + 1;
	}
	else
	{
		if (bitstream_read_flag(arg_1))
			return local_0;
		local_9 = bitstream_read_number(arg_1, 7);
		for (long local_10 = 0; local_10 < local_9; local_10++)
		{
			if (bitstream_read_flag(arg_1))
				local_8[local_10 >> 5] |= 1 << (local_10 & 31);
			else
				local_8[local_10 >> 5] &= ~(1 << (local_10 & 31));
		}
	}
	if (arg_1->mode != 4)
		return apply_acknowledgements(local_4, local_9, local_8, local_5);
	return local_0;
}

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
			long local_1 = message->time;
			long elapsed = network_time_now() - local_1;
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

/* The result copy is repeated inside the scan arm: with one copy the compiler keeps it in ECX for the two
   early exits, where retail reads the type again at every exit (0x96678, 0x966ad, 0x966b8). */
// @retail 0x965e0
long c_network_reliable_stream::get_next_event(long *sequence, long *size, long *time)
{
	long type = 0;
	bool sent = get_next_send(&type, sequence, size, time);
	long result = type;
	if (!sent && sequence_window_count(&m_message_window))
	{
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

/* 0x1a4840: the out-of-line copy of the window advance */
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

// Drops the oldest message from the window once it is settled or too old, or at once when asked to.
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
		if (!g_network_heap_allocator->allocator->get_info(data, &info))
			info = NONE;
		network_heap_release_block(g_network_heap_allocator, data);
		message->data = 0;
		sequence_window_advance(&m_message_window, sequence);
	}
}

void network_message_write_header(s_bitstream *stream, long type, long size);
void crc32_add_bytes(dword *crc_reference, void const *buffer, long buffer_size);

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

static __forceinline void stream_begin_writing(s_bitstream *arg_0, void *arg_1, long arg_2)
{
	arg_0->data = (byte *)arg_1;
	arg_0->size_in_bytes = arg_2;
	arg_0->byte_alignment = 1;
	arg_0->mode = 1;
	memset(arg_0->data, 0, arg_0->size_in_bytes);
	arg_0->bit_position = 0;
	arg_0->checkpoint_count = 0;
	arg_0->error = false;
	long local_0 = arg_0->mode;
	if (local_0 == 1)
	{
		arg_0->discarded_bit_count = 0;
		arg_0->rollback_count = 0;
	}
	else if (local_0 == 3 || local_0 == 4)
	{
		if (bitstream_read_number(arg_0, 32) == 0x64656267)
			arg_0->error = true;
		else
		{
			arg_0->bit_position = 0;
			arg_0->error = false;
		}
	}
}

// Encodes a message with a checksum, cuts it into 32 byte fragments and queues them for sending.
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
			s_allocator_globals *globals = g_network_heap_allocator;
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

// Joins the received fragments of the next message, checks and decodes it; false if none is whole.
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


void bitstream_write_flag(s_bitstream *arg_0, bool arg_1);

static __forceinline void stream_write_checked_from(s_bitstream *arg_0, volatile long const *arg_1, long arg_2)
{
	if (arg_2 < 32)
	{
		dword checked_value = (dword)*arg_1;
		if (checked_value >= (dword)(1 << arg_2))
		{
			char local_0[256];
			local_0[0] = 0;
			csprintf_256(local_0, "%u exceeds max value of %u", checked_value, 1 << arg_2);
		}
	}
	bitstream_write_number(arg_0, *arg_1, arg_2);
}

// @retail 0x95e40
bool c_network_reliable_stream::v4(long arg_0, s_bitstream *arg_1, long arg_2, long arg_3)
{
	long local_0 = m_message_window.newest;
	long local_1 = local_0 - m_next_sequence;
	stream_write_bit(arg_1, arg_0 != NONE);
	stream_write_checked(arg_1, local_0 & 0xff, 8);
	stream_write_checked(arg_1, local_1, 7);
	if (!local_1)
		is_send_window_clear = true;
	advance_acknowledgements();
	if (m_acknowledgement_window.valid)
	{
		long local_2 = m_acknowledgement_window.newest;
		long local_13 = local_2 & 0xff;
		--local_2;
		stream_write_checked(arg_1, local_13, 8);
		last_ack_sent = m_acknowledgement_window.newest;
		if (!sequence_window_count(&m_acknowledgement_window))
		{
			stream_write_bit(arg_1, false);
			stream_write_bit(arg_1, false);
			bitstream_write_flag(arg_1, is_peer_window_empty);
		}
		else if (sequence_window_count(&m_acknowledgement_window) <= 9)
		{
			long cursor = local_2;
			dword local_3;
			volatile long local_4;
			bool local_5 = false;
			local_4 = NONE;
			local_3 = 0;
			long local_6 = 0;
			for (; cursor > m_acknowledgement_window.oldest; cursor--, local_6++)
			{
				long local_7 = sequence_window_index(&m_acknowledgement_window, cursor);
				word *local_8 = 0;
				if (local_7 != NONE)
					local_8 = &m_acknowledgements[local_7];
				if (!(*local_8 & 1))
				{
					local_3 |= 1 << local_6;
					if (local_4 == NONE)
						local_4 = local_6;
					else
						local_5 = true;
				}
			}
			if (local_5)
			{
				stream_write_bit(arg_1, true);
				stream_write_bit(arg_1, false);
				for (long local_9 = 0; local_9 < 8; local_9++)
					stream_write_bit(arg_1, (local_3 & (1UL << local_9)) != 0);
			}
			else
			{
				stream_write_bit(arg_1, false);
				stream_write_bit(arg_1, true);
				stream_write_checked_from(arg_1, &local_4, 3);
			}
		}
		else
		{
			stream_write_bit(arg_1, true);
			stream_write_bit(arg_1, true);
			stream_write_bit(arg_1, false);
			stream_write_checked(arg_1, sequence_window_count(&m_acknowledgement_window) - 1, 7);
			for (; local_2 > m_acknowledgement_window.oldest; local_2--)
			{
				long local_10 = sequence_window_index(&m_acknowledgement_window, local_2);
				word *local_11 = 0;
				if (local_10 != NONE)
					local_11 = &m_acknowledgements[local_10];
				stream_write_bit(arg_1, !(*local_11 & 1));
			}
		}
	}
	else
	{
		stream_write_checked(arg_1, 0, 8);
		stream_write_bit(arg_1, true);
		stream_write_bit(arg_1, true);
		stream_write_bit(arg_1, true);
	}
	return false;
}
