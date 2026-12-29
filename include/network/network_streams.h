/* A connection uses the acknowledgement stream to track packet delivery and the message stream
   to carry message fragments. Both keep recent sequence numbers in ring buffers.
   A window is the range of sequence numbers still tracked, including gaps.
   The acknowledgement stream numbers packets. Its send window holds those we sent and its receive
   window those the peer, the machine at the other end, sent us. A sent packet counts as processed once
   its turn in send order has come and the connection has been told of its delivery or loss.
   The message stream numbers fragments, pieces of messages of up to 32 bytes. It has an outgoing
   and an incoming window of them. One packet can carry fragments of several messages.
   Start with c_network_stream for the shared packet interface. Its two implementations are
   c_network_message_stream and c_network_acknowledgement_stream.
   link_connection.h declares message_stream_queue_message, which queues a message for sending, and
   the functions that allocate the streams. */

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
enum e_outgoing_fragment_flags
{
	_outgoing_fragment_delivered_flag = 0x1,
	_outgoing_fragment_sent_flag = 0x2,
	_outgoing_fragment_queued_flag = 0x4,
	_outgoing_fragment_last_flag = 0x8      /* the end of a message */
};

/* Flags for incoming fragments. */
enum e_incoming_fragment_flags
{
	_incoming_fragment_received_flag = 0x1,
	_incoming_fragment_last_flag = 0x2
};

/* What has become of a packet. The last three are set in the order in which the packets were sent. */
enum e_sent_packet_flags
{
	_sent_packet_acknowledged_flag = 0x1,    /* counts as received, but its turn may still be to come */
	_sent_packet_reported_early_flag = 0x2,
	_sent_packet_delivered_flag = 0x4,       /* acknowledged when its turn came */
	_sent_packet_lost_flag = 0x8,
	_sent_packet_processed_flag = 0x10
};

/* What the acknowledgement stream finds out about a sent packet.
   get_next_event returns one of the first five events. A late acknowledgement of a lost
   packet still in the window updates round trip estimates and allows early retirement
   without a second delivery report. acknowledgement_stream_retire_oldest returns the last
   event through its output when it removes a packet. */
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

/* A range of sequence numbers whose records stand in a ring buffer: those after last_retired, up to
   and including newest. Equal bounds mean the window is empty. The head slot holds last_retired + 1.
   Link connections read the outgoing fragment bounds through s_network_stream_header in link_connection.h.
   The acknowledgement stream stores its windows at different offsets. */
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

/* One fragment to send, kept in case the packet that carries it is lost. The message stream frees
   outgoing fragments in order. A delivered fragment stays in the window until all earlier fragments
   have been delivered. */
struct s_outgoing_fragment
{
	byte flags;                     /* e_outgoing_fragment_flags */
	byte size;  /* bytes allocated for the fragment */
	word bit_count;
	void *data;
	long packet_sequence;  /* packet carrying this fragment, or NONE before sending and after its turn in send order */
};

/* One incoming fragment. A slot without the received flag marks a gap in the message. */
struct s_incoming_fragment
{
	byte flags;                     /* e_incoming_fragment_flags */
	byte size;  /* bytes allocated for the fragment */
	word bit_count;
	void *data;
};

/* One packet in the send window. Its size is in bytes and its send time and elapsed time are in
   milliseconds. The distance records how far ahead of the last processed sequence this packet was at send time. */
struct s_sent_packet
{
	long time;
	long size;
	long elapsed_time;  /* NONE until delivery or loss */
	word distance;
	word flags;                     /* e_sent_packet_flags */
};

/* What the two streams have in common: each writes and reads its own part of the connection's packets.
   The connection calls these methods through c_connection_client, a class with the same methods in
   link_connection.cpp, and reserves space for all participating clients before any writes to the shared packet.
   reserve_bits gets the size of the packet in bits as capacity and what the earlier clients have left
   of it as available. It returns the number of bits requested. write_packet receives that number as stream_bits
   and returns true if it defers data to another packet. reserved_bits covers later clients and the
   padding flag. read_packet returns an e_packet_read_result. The acknowledgement stream reads first
   and sets packet_sequence for the later readers, to NONE for an unnumbered packet.
   s_network_stream_header exposes the fields common to both stream pools. */
class c_network_stream
{
public:
	/* The connection never calls this. */
	virtual long unused_slot() { return 0; }

	/* Both derived streams return true to request closure when active and in error.
	   They supply a reason if asked. The base implementation always returns false. */
	virtual bool should_close(long *reason) { return false; }
	/* A true result asks for a packet. Setting reliable asks for a sequence number
	   so the sender can track delivery. The base stream requests neither. */
	virtual bool has_data(bool *reliable) { return false; }
	virtual long reserve_bits(long capacity, long available) { return 0; }
	virtual bool write_packet(long packet_sequence, s_bitstream *stream, long stream_bits, long reserved_bits)
	{
		return false;
	}
	virtual long read_packet(long *packet_sequence, s_bitstream *stream) { return 0; }
	/* Traps an unexpected report of early delivery, of a packet that arrived while an older one still waits.
	   The connection sends this report only to clients with _connection_client_delivered_flag, and neither
	   stream has that flag. The caller would pass a packet sequence, which this declaration leaves out. */
	virtual void packet_delivered() { __asm { int 3 } __assume(0); }
	/* Reports in send order whether a packet arrived or was lost. The packet is still in the send window
	   then. acknowledgement_stream_retire_oldest removes it later. */
	virtual void packet_retired(long packet_sequence, bool delivered) {}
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
	virtual void packet_retired(long packet_sequence, bool delivered);

	/* Read fragments only for a numbered packet. Return an e_packet_read_result. */
	virtual long read_packet(long *packet_sequence, s_bitstream *stream);

	/* Write queued fragments to a numbered packet and return true if a fragment does not fit.
	   The writer rolls back a fragment if it would leave too little room for the end marker
	   and reserved_bits. Those bits cover the later clients and the padding flag.
	   Set has_error if even the first fragment fails to fit.
	   An unnumbered packet carries no fragments and returns false. */
	virtual bool write_packet(long packet_sequence, s_bitstream *stream, long stream_bits, long reserved_bits);

	bool m_active;
	bool has_error;
	long m_owner;  /* the connection passes zero at allocation */
	c_network_message_type_table *codec_table;  /* selects the encoder or decoder by message type */
	s_sequence_window m_outgoing_window;
	s_outgoing_fragment m_outgoing_fragments[k_stream_window_size];
	s_sequence_window m_incoming_window;
	s_incoming_fragment m_incoming_fragments[k_stream_window_size];
	long m_outgoing_bytes;
	long m_incoming_bytes;
};

/* Tracks outgoing packets and reports incoming gaps. The connection processes outcomes
   in send order but can retain lost packets for late acknowledgements. */
class c_network_acknowledgement_stream : public c_network_stream
{
public:
	/* Write the send window and receipt information and always return false.
	   Even an unnumbered packet carries this information. Until the receive window is valid,
	   write a marker that means there is no receipt report. */
	virtual bool write_packet(long packet_sequence, s_bitstream *stream, long stream_bits, long reserved_bits);
	virtual bool should_close(long *reason);

	/* Return true if the send window is not clear or another receipt report is due.
	   Leave reliable unchanged. This stream never requests a packet number. */
	virtual bool has_data(bool *reliable);

	/* Return an estimate of the header and gap bits, after advancing past received packets.
	   Omit the eight-bit acknowledgement and the bit that says whether the peer has processed all sends.
	   Allow eight bits for a single gap in a short window, though its position takes only three. */
	virtual long reserve_bits(long capacity, long available);

	/* Read the header and apply any receipt report. Return an e_packet_read_result.
	   Store the sequence in packet_sequence, or NONE for an unnumbered packet. Closure rejects
	   the packet without setting packet_sequence. Skip mode substitutes our newest send sequence
	   for a numbered packet and ignores the report. */
	virtual long read_packet(long *packet_sequence, s_bitstream *stream);
	/* A trap that is never reached. This stream finds out the outcomes itself and does not ask to be told. */
	virtual void packet_retired(long packet_sequence, bool delivered) { __asm { int 3 } __assume(0); }

	/* Advance the receive window up to its first gap. */
	void advance_receive_window();

	/* Settles the next packet in send order as delivered or lost and returns true.
	   Returns false if there is no next packet or its outcome is still unknown.
	   Reports the event, sequence, size in bytes and elapsed time in milliseconds.
	   An earlier delivery report gives _packet_event_early_turn. */
	bool process_next_outcome(long *event_type, long *sequence, long *size, long *elapsed_time);

	/* Return the next packet's delivery or loss event in send order if its outcome is known.
	   If it still waits, look for an early delivery among the packets before the newest.
	   Return _packet_event_none if none qualify. */
	long get_next_event(long *sequence, long *size, long *elapsed_time);

	/* Open a send slot and return the new packet's sequence number. Record the send time in milliseconds.
	   Return NONE on error or if the window cannot advance. */
	long allocate_sequence(long send_time);

	/* Moves the receive window along with the send window that the peer gives in each packet.
	   Expands the peer's eight-bit sequence into packet_sequence, or stores NONE if unnumbered.
	   distance counts back to the last packet the peer processed. Gaps up to that one are dropped.
	   Returns _packet_read_rejected below the new lower bound or at it for numbered packets.
	   Otherwise returns _packet_read_done. */
	long apply_peer_send_window(long *packet_sequence, long sequence, bool has_sequence, long distance);

	/* Mark the sequence accepted by apply_peer_send_window as received, leaving earlier gaps.
	   Pass NONE to do nothing. */
	void mark_received(long sequence);

	/* Smooth the round trip and its deviation on delivery. Increase the backoff on loss. Times are milliseconds. */
	void update_round_trip(long event_type, long round_trip_time, long sequence, long now);

	/* Apply the peer's receipt report. sequence gives the low eight bits of its receive window's
	   upper bound, which counts as received even if the peer skipped packets.
	   Set bits mark missing packets. Bit 0 marks the packet just before the upper bound,
	   bit 1 the packet before that. Beyond the mask, count packets as received unless we had
	   already processed them when we sent the packet at the upper bound.
	   Return _packet_read_rejected if the report falls more than stale_ack_tolerance packets
	   behind the send window's lower bound. Otherwise return _packet_read_done.
	   peer_confirms_all_sends_processed means the peer reports no gaps and echoes what we last told
	   it, that we had processed all our sends.
	   Clear is_send_window_clear even on rejection. Set it only if the peer confirms this, the report
	   covers our newest send and all sends are still processed. */
	long apply_acknowledgements(long sequence, long bit_count, dword const *missing_bits,
		bool peer_confirms_all_sends_processed);

	bool m_active;
	bool has_error;
	long m_owner;  /* the connection passes zero at allocation */
	s_sequence_window m_receive_window;  /* packets from the peer */
	s_sequence_window m_send_window;     /* packets to the peer */
	long m_last_processed_sequence;  /* in send order */
	long m_outstanding_bytes;  /* bytes still waiting for their turn in send order */
	word m_receipts[k_sent_packet_window_size];     /* the receive window's slots: one if the packet has come in */
	s_sent_packet m_sent_packets[k_sent_packet_window_size];
	long m_highest_acknowledged_sequence;  /* starts one below the newest sequence of the send window */
	long last_ack_sent;  /* upper bound of the receive window in our last report */
	long peer_window_base;  /* highest sequence that the peer says it has processed, zero at first */
	/* The last packet from the peer gave a distance of zero, so the peer has processed even its newest send. */
	bool peer_has_processed_all_sends;
	/* The flag starts set. It also becomes set when we report that all sends are processed or the peer
	   confirms that report for our newest send. Allocating a packet sequence or receiving a report
	   that does not confirm this clears the flag, and has_data then asks for another packet. */
	bool is_send_window_clear;

	/* The most recent acknowledgement and round trip estimates. All times are in milliseconds. */
	long m_last_acknowledgement_time;
	long m_last_round_trip;
	/* The packet that gave m_last_round_trip. One report can acknowledge several packets, newest
	   first, so this can be below m_highest_acknowledged_sequence. */
	long m_last_round_trip_sequence;
	long m_round_trip_minimum;
	long m_round_trip_average;
	long m_round_trip_deviation;
	long m_timeout;  /* a packet unacknowledged for this long plus the backoff counts as lost */
	long m_backoff;  /* extra wait after a loss, reduced by successful replies */
};

CHECK_SIZE(s_sequence_window, 0x1c);
CHECK_SIZE(c_network_message_stream, 0x2850);
CHECK_SIZE(c_network_acknowledgement_stream, 0x97c);
CHECK_LAYOUT(offsetof(c_network_acknowledgement_stream, m_send_window) == 0x28 &&
	offsetof(c_network_acknowledgement_stream, m_last_processed_sequence) == 0x44 &&
	offsetof(c_network_acknowledgement_stream, m_outstanding_bytes) == 0x48 &&
	offsetof(c_network_acknowledgement_stream, m_highest_acknowledged_sequence) == 0x94c &&
	offsetof(c_network_acknowledgement_stream, m_round_trip_minimum) == 0x968);

/* Reset both fragment windows, byte counts and error. Free held fragments if active. */
void __fastcall message_stream_reset(s_network_stream_header *header);

/* Reassemble and decode the next message. Return true on success.
   Supply writable type and size outputs and room for the decoded message. The reader clears
   the byte count specified by the accepted header. Incomplete messages stay queued and return false.
   A bad checksum or failed decode consumes the message, sets the stream error and returns false. */
bool __stdcall message_stream_read_message(
	s_network_stream_header *header, long *message_type, long *message_size, void *message_data);

/* Forgets all packets in both directions. The low eight bits of the scaled clock seed the send window. The
   receive window stays invalid until a packet from the peer establishes its starting sequence. */
void __fastcall acknowledgement_stream_reset(s_network_stream_header *header);

/* Record the packet's estimated wire size in bytes and add it to the outstanding total.
   Call once per sequence while it is in the send window. */
void __fastcall acknowledgement_stream_set_packet_size(
	c_network_acknowledgement_stream *stream, long sequence, long size);

/* Takes the oldest packet out of the send window once the stream no longer needs it and returns true.
   On success, give its sequence and _packet_event_forgotten.
   Otherwise return false with _packet_event_none and leave the sequence alone.
   A lost packet can retire on a late acknowledgement or once its age reaches the current timeout plus the
   extra retention time. Forced retirement skips the wait but still requires the connection to have
   processed the packet. */
bool __stdcall acknowledgement_stream_retire_oldest(
	c_network_acknowledgement_stream *stream, bool force, long *event_type, long *sequence);

#endif
