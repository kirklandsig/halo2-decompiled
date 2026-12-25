/* A connection uses the reliable stream to track packet delivery and the unreliable stream
   to carry message fragments. Both keep recent sequence numbers in ring buffers. */

#ifndef NETWORK_STREAMS_H
#define NETWORK_STREAMS_H

#include "base_definitions.h"
#include <stddef.h>

struct s_bitstream;

/* The head slot holds sequence number oldest + 1. The window includes newest,
   so equal bounds mean the window is empty. */
struct s_sequence_window
{
	bool valid;
	byte unknown01[3];
	long capacity;
	long newest;
	long oldest;
	long size;
	long head;
	long count;
};

/* Each outgoing entry holds one fragment. Bits 0 and 1 record delivery and transmission.
   Bit 2 queues the fragment for sending and bit 3 marks the end of a message. */
struct s_stream_message
{
	byte flags;
	byte size;
	word bit_count;
	void *data;
	long packet_sequence;
};

/* On receipt, bit 0 distinguishes a filled slot from a gap and bit 1 marks the final fragment. */
struct s_stream_fragment
{
	byte flags;
	byte size;
	word bit_count;
	void *data;
};

/* A packet's size is in bytes and its send time and elapsed time are in milliseconds.
   The distance records how far ahead of the last processed sequence this packet was at send time. */
struct s_reliable_message
{
	long time;
	long size;
	long elapsed_time;
	word distance;
	/* Bits 0 and 1 mark acknowledgement and early reporting. Bits 2 and 3 record delivery
	   or loss in send order. Bit 4 marks a packet already processed in that order. */
	word flags;
};

/* The connection calls these methods through c_connection_client. It reserves space for
   every stream before asking any of them to write to the shared packet. */
class c_network_stream
{
public:
	virtual long v0() { return 0; }
	virtual bool v1(long *reason) { return false; }
	virtual bool v2(bool *pending) { return false; }
	virtual long v3(long a, long b) { return 0; }
	virtual bool v4(long identifier, s_bitstream *stream, long unused, long reserved_bits) { return false; }
	virtual long v5(long const *identifier, s_bitstream *stream) { return 0; }
	virtual void v6() { __asm { int 3 } __assume(0); }
	virtual void v7(long identifier, bool delivered) {}
};

/* The original virtual table for the unreliable stream is at 0x450db8. */
class c_network_unreliable_stream : public c_network_stream
{
public:
	virtual bool v1(long *reason);
	virtual bool v2(bool *pending);
	virtual long v3(long a, long b);
	virtual void v7(long identifier, bool delivered);
	virtual long v5(long const *identifier, s_bitstream *stream);
	virtual bool v4(long identifier, s_bitstream *stream, long unused, long reserved_bits);

	bool m_active;
	bool has_error;
	long m_owner;
	void *codec_table;
	s_sequence_window m_message_window;
	s_stream_message m_messages[512];
	s_sequence_window m_fragment_window;
	s_stream_fragment m_fragments[512];
	long m_message_bytes;
	long m_fragment_bytes;
};

/* The original virtual table for the reliable stream is at 0x450dd8. */
class c_network_reliable_stream : public c_network_stream
{
public:
	virtual bool v4(long identifier, s_bitstream *stream, long stream_bits, long reserved_bits);
	virtual bool v1(long *reason);
	virtual bool v2(bool *pending);
	virtual long v3(long a, long b);
	virtual long v5(long const *identifier, s_bitstream *stream);
	virtual void v7(long identifier, bool delivered) { __asm { int 3 } __assume(0); }
	void advance_acknowledgements();
	bool get_next_send(long *type, long *sequence, long *size, long *time);
	long get_next_event(long *sequence, long *size, long *time);
	long allocate_sequence(long time);
	long read_acknowledgement(long *message_sequence, long sequence, bool valid, long distance);
	void mark_received(long sequence);
	void update_round_trip(long type, long round_trip_time, long sequence, long time);
	long apply_acknowledgements(long sequence, long bit_count, dword const *bits, bool complete);

	bool m_active;
	bool has_error;
	long m_owner;
	s_sequence_window m_acknowledgement_window;
	s_sequence_window m_message_window;
	long m_next_sequence;
	long m_bytes;
	word m_acknowledgements[0x80];
	s_reliable_message m_messages[0x80];
	long m_last_sequence;
	long last_ack_sent;
	long peer_window_base;
	bool is_peer_window_empty;
	bool is_send_window_clear;
	long m_unknown95c;
	long m_unknown960;
	long m_unknown964;
	long m_round_trip_minimum;
	long m_round_trip_average;
	long m_round_trip_deviation;
	long m_timeout;
	long m_backoff;
};

typedef char assert_sequence_window_size[(sizeof(s_sequence_window) == 0x1c) ? 1 : -1];
typedef char assert_network_unreliable_stream_size[(sizeof(c_network_unreliable_stream) == 0x2850) ? 1 : -1];
typedef char assert_network_reliable_stream_size[(sizeof(c_network_reliable_stream) == 0x97c) ? 1 : -1];
typedef char assert_network_reliable_stream_layout[(
	offsetof(c_network_reliable_stream, m_message_window) == 0x28 &&
	offsetof(c_network_reliable_stream, m_next_sequence) == 0x44 &&
	offsetof(c_network_reliable_stream, m_bytes) == 0x48 &&
	offsetof(c_network_reliable_stream, m_last_sequence) == 0x94c &&
	offsetof(c_network_reliable_stream, m_round_trip_minimum) == 0x968) ? 1 : -1];

struct s_network_stream_header;

/* Reset releases both the outgoing queue and any fragments waiting for the rest of a message. */
void __fastcall unreliable_stream_reset(s_network_stream_header *header);

/* The low eight bits of the scaled clock seed the send window. The receive window stays invalid until a
   packet from the peer establishes its starting sequence. */
void __fastcall reliable_stream_reset(s_network_stream_header *header);

void __fastcall reliable_stream_set_message_size(c_network_reliable_stream *stream, long sequence, long size);

/* A lost packet can retire on a late acknowledgement or once its age reaches the current timeout plus the
   extra retention time. Forced retirement skips the wait but still requires the connection to have
   processed the packet. */
bool __stdcall reliable_stream_retire_oldest(
	c_network_reliable_stream *stream, bool force, long *type, long *sequence);

/* Wait for every fragment through the first end marker before removing any from the window. An incomplete
   message returns false. A bad checksum, header or payload also sets the stream error. */
bool __stdcall unreliable_stream_read_message(
	s_network_stream_header *header, long *message_type, long *message_size, void *message_data);

#endif
