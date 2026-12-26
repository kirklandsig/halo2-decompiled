/* A connection uses the acknowledgement stream to track packet delivery and the message stream
   to carry message fragments. Both keep recent sequence numbers in ring buffers. */

#ifndef NETWORK_STREAMS_H
#define NETWORK_STREAMS_H

#include "base_definitions.h"
#include "layout_checks.h"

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

enum
{
	k_stream_window_size = 512,             /* fragments of messages that may wait, in each direction */
	k_stream_fragment_size = 32,
	k_stream_fragment_size_shift = 5,
	k_stream_fragment_bits = k_stream_fragment_size * 8,
	k_sent_packet_window_size = 128
};

/* A fragment on its way out. */
enum e_stream_message_flags
{
	_stream_message_delivered_flag = 0x1,
	_stream_message_sent_flag = 0x2,
	_stream_message_queued_flag = 0x4,
	_stream_message_last_flag = 0x8         /* the end of a message */
};

/* Each outgoing entry holds one fragment. */
struct s_stream_message
{
	byte flags;                     /* e_stream_message_flags */
	byte size;
	word bit_count;
	void *data;
	long packet_sequence;
};

/* A slot for a fragment that comes in. Without the first flag it is a gap. */
enum e_stream_fragment_flags
{
	_stream_fragment_received_flag = 0x1,
	_stream_fragment_last_flag = 0x2
};

struct s_stream_fragment
{
	byte flags;                     /* e_stream_fragment_flags */
	byte size;
	word bit_count;
	void *data;
};

/* What has become of a packet. The last three are set in the order in which the packets were sent. */
enum e_sent_packet_flags
{
	_sent_packet_acknowledged_flag = 0x1,
	_sent_packet_reported_early_flag = 0x2,
	_sent_packet_delivered_flag = 0x4,
	_sent_packet_lost_flag = 0x8,
	_sent_packet_processed_flag = 0x10
};

/* What the acknowledgement stream tells the connection about a packet. */
enum e_packet_event
{
	_packet_event_none,
	_packet_event_delivered,        /* in its turn */
	_packet_event_early_turn,       /* the turn of a packet that was reported early */
	_packet_event_lost,
	_packet_event_delivered_early,  /* while an older packet still waits */
	_packet_event_found_after_loss, /* acknowledged after all */
	_packet_event_forgotten         /* the oldest one has left the window */
};

/* What came of reading a client's part of a packet. */
enum e_packet_read_result
{
	_packet_read_done,
	_packet_read_discard_rest,      /* the packet counts, but what follows is not read */
	_packet_read_rejected,          /* outside the window, or no room for it */
	_packet_read_malformed
};

/* A packet's size is in bytes and its send time and elapsed time are in milliseconds.
   The distance records how far ahead of the last processed sequence this packet was at send time. */
struct s_sent_packet
{
	long time;
	long size;
	long elapsed_time;
	word distance;
	word flags;                     /* e_sent_packet_flags */
};

/* The connection calls these methods through c_connection_client. It reserves space for
   every stream before asking any of them to write to the shared packet. */
class c_network_stream
{
public:
	virtual long unused_slot() { return 0; }
	virtual bool should_close(long *reason) { return false; }
	virtual bool has_data(bool *pending) { return false; }
	virtual long reserve_bits(long capacity, long available) { return 0; }
	virtual bool write_packet(long identifier, s_bitstream *stream, long stream_bits, long reserved_bits) { return false; }
	virtual long read_packet(long const *identifier, s_bitstream *stream) { return 0; }
	virtual void message_delivered() { __asm { int 3 } __assume(0); }
	virtual void message_retired(long identifier, bool delivered) {}
};

/* The original virtual table for the message stream is at 0x450db8. */
class c_network_message_stream : public c_network_stream
{
public:
	virtual bool should_close(long *reason);
	virtual bool has_data(bool *pending);
	virtual long reserve_bits(long capacity, long available);
	virtual void message_retired(long identifier, bool delivered);
	virtual long read_packet(long const *identifier, s_bitstream *stream);
	virtual bool write_packet(long identifier, s_bitstream *stream, long stream_bits, long reserved_bits);

	bool m_active;
	bool has_error;
	long m_owner;
	void *codec_table;
	s_sequence_window m_message_window;
	s_stream_message m_messages[k_stream_window_size];
	s_sequence_window m_fragment_window;
	s_stream_fragment m_fragments[k_stream_window_size];
	long m_message_bytes;
	long m_fragment_bytes;
};

/* The original virtual table for the acknowledgement stream is at 0x450dd8. */
class c_network_acknowledgement_stream : public c_network_stream
{
public:
	virtual bool write_packet(long identifier, s_bitstream *stream, long stream_bits, long reserved_bits);
	virtual bool should_close(long *reason);
	virtual bool has_data(bool *pending);
	virtual long reserve_bits(long capacity, long available);
	virtual long read_packet(long const *identifier, s_bitstream *stream);
	virtual void message_retired(long identifier, bool delivered) { __asm { int 3 } __assume(0); }
	void advance_acknowledgements();
	bool get_next_send(long *event_type, long *sequence, long *size, long *elapsed_time);
	long get_next_event(long *sequence, long *size, long *elapsed_time);
	long allocate_sequence(long send_time);
	long read_acknowledgement(long *message_sequence, long sequence, bool has_sequence, long distance);
	void mark_received(long sequence);
	void update_round_trip(long event_type, long round_trip_time, long sequence, long now);
	long apply_acknowledgements(long sequence, long bit_count, dword const *missing_bits, bool complete);

	bool m_active;
	bool has_error;
	long m_owner;
	s_sequence_window m_acknowledgement_window;
	s_sequence_window m_message_window;
	long m_next_sequence;
	long m_bytes;
	word m_acknowledgements[k_sent_packet_window_size];     /* one if the packet has come in */
	s_sent_packet m_messages[k_sent_packet_window_size];
	long m_last_sequence;
	long last_ack_sent;
	long peer_window_base;
	bool is_peer_window_empty;
	bool is_send_window_clear;
	/* The last acknowledgement: when it came, its round trip and its packet. Nothing reads these three. */
	long m_last_acknowledgement_time;
	long m_last_round_trip;
	long m_last_acknowledged_sequence;
	long m_round_trip_minimum;
	long m_round_trip_average;
	long m_round_trip_deviation;
	long m_timeout;
	long m_backoff;
};

CHECK_SIZE(s_sequence_window, 0x1c);
CHECK_SIZE(c_network_message_stream, 0x2850);
CHECK_SIZE(c_network_acknowledgement_stream, 0x97c);
CHECK_LAYOUT(offsetof(c_network_acknowledgement_stream, m_message_window) == 0x28 &&
	offsetof(c_network_acknowledgement_stream, m_next_sequence) == 0x44 &&
	offsetof(c_network_acknowledgement_stream, m_bytes) == 0x48 &&
	offsetof(c_network_acknowledgement_stream, m_last_sequence) == 0x94c &&
	offsetof(c_network_acknowledgement_stream, m_round_trip_minimum) == 0x968);

struct s_network_stream_header;

/* Reset releases both the outgoing queue and any fragments waiting for the rest of a message. */
void __fastcall message_stream_reset(s_network_stream_header *header);

/* The low eight bits of the scaled clock seed the send window. The receive window stays invalid until a
   packet from the peer establishes its starting sequence. */
void __fastcall acknowledgement_stream_reset(s_network_stream_header *header);

void __fastcall acknowledgement_stream_set_message_size(c_network_acknowledgement_stream *stream, long sequence, long size);

/* A lost packet can retire on a late acknowledgement or once its age reaches the current timeout plus the
   extra retention time. Forced retirement skips the wait but still requires the connection to have
   processed the packet. */
bool __stdcall acknowledgement_stream_retire_oldest(
	c_network_acknowledgement_stream *stream, bool force, long *event_type, long *sequence);

/* Wait for every fragment through the first end marker before removing any from the window. An incomplete
   message returns false. A bad checksum, header or payload also sets the stream error. */
bool __stdcall message_stream_read_message(
	s_network_stream_header *header, long *message_type, long *message_size, void *message_data);

#endif
