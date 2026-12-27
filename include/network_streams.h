/* A connection uses the acknowledgement stream to track packet delivery and the message stream
   to carry message fragments. Both keep recent sequence numbers in ring buffers.
   A window is the range of sequence numbers still tracked, including gaps.
   Start with c_network_stream for the shared packet interface. Its two implementations are
   c_network_message_stream and c_network_acknowledgement_stream. */

#ifndef NETWORK_STREAMS_H
#define NETWORK_STREAMS_H

#include "base_definitions.h"
#include "bitstream.h"
#include "layout_checks.h"

enum
{
	k_stream_window_size = 512,             /* fragments of messages that may wait, in each direction */
	k_stream_fragment_size_shift = 5,
	k_stream_fragment_size = 1 << k_stream_fragment_size_shift,  /* bytes */
	k_stream_fragment_bits = k_stream_fragment_size * k_stream_bits_per_byte,
	k_sent_packet_window_size = 128
};

/* Flags for outgoing fragments. */
enum e_stream_message_flags
{
	_stream_message_delivered_flag = 0x1,
	_stream_message_sent_flag = 0x2,
	_stream_message_queued_flag = 0x4,
	_stream_message_last_flag = 0x8         /* the end of a message */
};

/* Flags for incoming fragments. */
enum e_stream_fragment_flags
{
	_stream_fragment_received_flag = 0x1,
	_stream_fragment_last_flag = 0x2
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

/* What happened to a packet. get_next_event returns one of the first five to the connection.
   An acknowledgement after a loss updates the round trip estimates and lets the packet retire
   without waiting for the retention deadline. The connection gets no second delivery report.
   acknowledgement_stream_retire_oldest gives the last value for a packet that it removes. */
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
	_packet_read_rejected,          /* outside the window, no room for it, or the stream requests closure */
	_packet_read_malformed
};

class c_network_message_type_table;
struct s_network_stream_header;

/* The head slot holds sequence number last_retired + 1. The window includes newest,
   so equal bounds mean the window is empty. For the outgoing fragment window,
   link connections read the bounds through s_network_stream_header in link_connection.h.
   The acknowledgement stream has its own layout for its two windows. */
struct s_sequence_window
{
	bool valid;
	byte unknown01[3];
	long capacity;  /* maximum sequence span */
	long newest;
	long last_retired;
	long size;  /* number of ring slots, used to wrap head */
	long head;
	long count;  /* includes gaps between arrivals */
};

/* The message stream frees outgoing fragments in order. A delivered fragment stays
   in the window until all earlier fragments have been delivered. */
struct s_stream_message
{
	byte flags;                     /* e_stream_message_flags */
	byte size;  /* bytes allocated for the fragment */
	word bit_count;
	void *data;
	long packet_sequence;  /* packet carrying this fragment, or NONE before sending and after retirement */
};

/* One incoming fragment. A slot without the received flag marks a gap in the message. */
struct s_stream_fragment
{
	byte flags;                     /* e_stream_fragment_flags */
	byte size;  /* bytes allocated for the fragment */
	word bit_count;
	void *data;
};

/* A packet's size is in bytes and its send time and elapsed time are in milliseconds.
   The distance records how far ahead of the last processed sequence this packet was at send time. */
struct s_sent_packet
{
	long time;
	long size;
	long elapsed_time;  /* NONE until delivery or loss */
	word distance;
	word flags;                     /* e_sent_packet_flags */
};

/* The connection calls these methods through c_connection_client. It reserves space for
   every stream before asking any of them to write to the shared packet.
   reserve_bits returns the number of bits this stream requests. The connection passes
   that number to write_packet as stream_bits. reserved_bits covers the later clients
   and the padding flag. A true result from write_packet means the client defers data
   to another packet. The connection uses s_network_stream_header for the fields
   common to both stream pools. */
class c_network_stream
{
public:
	virtual long unused_slot() { return 0; }

	/* Both derived streams return true to request closure when active and in error.
	   They supply a reason if asked. The base implementation always returns false. */
	virtual bool should_close(long *reason) { return false; }
	/* A true result asks for a packet. Setting reliable asks for a sequence number
	   so the sender can track delivery. The base stream requests neither. */
	virtual bool has_data(bool *reliable) { return false; }
	virtual long reserve_bits(long capacity, long available) { return 0; }
	virtual bool write_packet(long identifier, s_bitstream *stream, long stream_bits, long reserved_bits)
	{
		return false;
	}
	virtual long read_packet(long *identifier, s_bitstream *stream) { return 0; }
	/* Trap an unexpected early delivery notification.
	   Neither stream registers for early delivery, so this trap never takes a packet sequence. */
	virtual void message_delivered() { __asm { int 3 } __assume(0); }
	virtual void message_retired(long identifier, bool delivered) {}
};

/* The connection queues outgoing fragments here and collects incoming ones until a message is complete. */
class c_network_message_stream : public c_network_stream
{
public:
	virtual bool should_close(long *reason);

	/* Returns true and sets reliable only when a fragment waits to be sent.
	   Queued fragments need a numbered packet. */
	virtual bool has_data(bool *reliable);

	/* Reserve the two bits that end the fragment list. */
	virtual long reserve_bits(long capacity, long available);

	/* Queue lost fragments again and free consecutive deliveries from the front. */
	virtual void message_retired(long identifier, bool delivered);

	/* Read fragments only for a numbered packet. Return an e_packet_read_result. */
	virtual long read_packet(long *identifier, s_bitstream *stream);

	/* Write queued fragments to a numbered packet and return true if a fragment does not fit.
	   The writer rolls back a fragment if it would leave too little room for the end marker
	   and reserved_bits. Those bits cover the later clients and the padding flag.
	   Set has_error if even the first fragment fails to fit.
	   An unnumbered packet carries no fragments and returns false. */
	virtual bool write_packet(long identifier, s_bitstream *stream, long stream_bits, long reserved_bits);

	bool m_active;
	bool has_error;
	long m_owner;  /* the connection passes zero at allocation */
	c_network_message_type_table *codec_table;  /* selects the encoder or decoder by message type */
	s_sequence_window m_message_window;
	s_stream_message m_messages[k_stream_window_size];
	s_sequence_window m_fragment_window;
	s_stream_fragment m_fragments[k_stream_window_size];
	long m_message_bytes;
	long m_fragment_bytes;
};

/* The connection tracks outgoing packets until delivery or loss and reports gaps in incoming packets. */
class c_network_acknowledgement_stream : public c_network_stream
{
public:
	/* Write the send window and receipt information and always return false.
	   Even an unnumbered packet carries this information. Until the receive window is valid,
	   write a marker that means there is no receipt report. */
	virtual bool write_packet(long identifier, s_bitstream *stream, long stream_bits, long reserved_bits);
	virtual bool should_close(long *reason);

	/* Return true if outstanding sends or receipts give the connection a reason to send a packet.
	   Leave the output unchanged. This stream does not request a new packet number. */
	virtual bool has_data(bool *reliable);

	/* Advance past received packets and estimate the bits for the header and gaps.
	   The estimate omits the acknowledged sequence. With no gaps, it also omits the bit
	   that tells whether the peer has processed all its sends. */
	virtual long reserve_bits(long capacity, long available);

	/* Read the peer's packet header and apply its receipt report if present.
	   Give the other readers the packet sequence through identifier, or NONE for an unnumbered packet.
	   In skip mode, use the local send window's newest sequence for a numbered packet
	   and leave the receipt report unapplied. Return an e_packet_read_result. */
	virtual long read_packet(long *identifier, s_bitstream *stream);
	virtual void message_retired(long identifier, bool delivered) { __asm { int 3 } __assume(0); }

	/* Advance the receive window up to its first gap. */
	void advance_acknowledgements();

	/* Return true when the next packet in send order has a delivery or loss to report.
	   Give its size in bytes and elapsed time in milliseconds.
	   Return false if the next packet is absent or still waiting. */
	bool get_next_send(long *event_type, long *sequence, long *size, long *elapsed_time);

	/* Return the next packet's delivery or loss event in send order if its outcome is known.
	   If it still waits, look for an early delivery among the packets before the newest.
	   Return _packet_event_none if none qualify. */
	long get_next_event(long *sequence, long *size, long *elapsed_time);

	/* Open a send slot and return the new packet's sequence number. Record the send time in milliseconds.
	   Return NONE on error or if the window cannot advance. */
	long allocate_sequence(long send_time);

	/* Expand the peer's eight-bit sequence into packet_sequence, or store NONE for an unnumbered packet.
	   distance counts packets back to the last one the peer processed in send order. Drop older gaps.
	   Return _packet_read_rejected below the window or at its lower bound for a numbered packet,
	   otherwise _packet_read_done. */
	long read_acknowledgement(long *packet_sequence, long sequence, bool has_sequence, long distance);

	/* Mark a packet received and leave gaps for earlier packets still missing. Ignore NONE. */
	void mark_received(long sequence);

	/* Smooth the round trip and its deviation on delivery. Increase the backoff on loss. Times are milliseconds. */
	void update_round_trip(long event_type, long round_trip_time, long sequence, long now);

	/* Applies the peer's report to the send window. sequence gives the low eight bits of the upper bound of the
	   peer's receive window, which counts as received. The peer can move that bound past packets that never
	   arrived. Bit 0 of missing_bits marks its predecessor missing. Return _packet_read_rejected for a report
	   too far behind the send window, otherwise _packet_read_done.
	   complete is true when the peer reports no gaps and echoes that we had processed all our sends.
	   Processed packets can still occupy slots in the send window.
	   If that report covers the newest send and all sends have been processed, set is_send_window_clear. */
	long apply_acknowledgements(long sequence, long bit_count, dword const *missing_bits, bool complete);

	bool m_active;
	bool has_error;
	long m_owner;  /* the connection passes zero at allocation */
	s_sequence_window m_acknowledgement_window;
	s_sequence_window m_message_window;
	long m_last_processed_sequence;  /* in send order */
	long m_bytes;  /* bytes still waiting for their turn in send order */
	word m_acknowledgements[k_sent_packet_window_size];     /* one if the packet has come in */
	s_sent_packet m_messages[k_sent_packet_window_size];
	long m_last_sequence;  /* highest sequence acknowledged by the peer */
	long last_ack_sent;  /* upper bound of the receive window in our last report */
	long peer_window_base;  /* highest lower bound advertised by the peer */
	/* A zero distance in the last report means the peer processed even its newest send. */
	bool peer_has_processed_all_sends;
	bool is_send_window_clear;

	/* The most recent acknowledgement and round trip estimates. All times are in milliseconds. */
	long m_last_acknowledgement_time;
	long m_last_round_trip;
	long m_last_acknowledged_sequence;
	long m_round_trip_minimum;
	long m_round_trip_average;
	long m_round_trip_deviation;
	long m_timeout;
	long m_backoff;  /* extra wait after a loss, reduced by successful replies */
};

CHECK_SIZE(s_sequence_window, 0x1c);
CHECK_SIZE(c_network_message_stream, 0x2850);
CHECK_SIZE(c_network_acknowledgement_stream, 0x97c);
CHECK_LAYOUT(offsetof(c_network_acknowledgement_stream, m_message_window) == 0x28 &&
	offsetof(c_network_acknowledgement_stream, m_last_processed_sequence) == 0x44 &&
	offsetof(c_network_acknowledgement_stream, m_bytes) == 0x48 &&
	offsetof(c_network_acknowledgement_stream, m_last_sequence) == 0x94c &&
	offsetof(c_network_acknowledgement_stream, m_round_trip_minimum) == 0x968);

/* Reset releases both the outgoing queue and any fragments waiting for the rest of a message. */
void __fastcall message_stream_reset(s_network_stream_header *header);

/* Reassemble and decode the next message and return true on success.
   If any fragment through the first end marker is missing, return false and leave the message queued.
   A bad checksum, header or payload consumes the message, sets the stream error and returns false. */
bool __stdcall message_stream_read_message(
	s_network_stream_header *header, long *message_type, long *message_size, void *message_data);

/* Forgets all packets in both directions. The low eight bits of the scaled clock seed the send window. The
   receive window stays invalid until a packet from the peer establishes its starting sequence. */
void __fastcall acknowledgement_stream_reset(s_network_stream_header *header);

/* Count size bytes against the outstanding total for a sequence in the send window. */
void __fastcall acknowledgement_stream_set_message_size(
	c_network_acknowledgement_stream *stream, long sequence, long size);

/* Return true if the stream removes the oldest packet from the send window.
   On success, give its sequence and _packet_event_forgotten.
   Otherwise return false with _packet_event_none and leave the sequence alone.
   A lost packet can retire on a late acknowledgement or once its age reaches the current timeout plus the
   extra retention time. Forced retirement skips the wait but still requires the connection to have
   processed the packet. */
bool __stdcall acknowledgement_stream_retire_oldest(
	c_network_acknowledgement_stream *stream, bool force, long *event_type, long *sequence);

#endif
