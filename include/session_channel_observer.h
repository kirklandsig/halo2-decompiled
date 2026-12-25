/* Up to four sessions share the network observer's fifteen channels to remote machines.
   The observer tracks delivery and delay on each connection and divides the available
   bandwidth between game messages and voice. */

#ifndef SESSION_CHANNEL_OBSERVER_H
#define SESSION_CHANNEL_OBSERVER_H

#include "base_definitions.h"
#include "network_address_checks.h"
#include "link_connection.h"
#include "network_channel_owner.h"
#include "network_traffic_samples.h"
#include "network_qos.h"
#include <xtl.h>

#define MAXIMUM_OBSERVER_OWNERS 4
#define MAXIMUM_OBSERVER_CHANNELS 15

struct s_network_session_id
{
	long a;
	long b;
};

/* Each 0x24-byte owner record holds the session ID and the session key registered
   with the transport. A key_index of NONE disables address lookup for this owner. */
struct s_network_observer_owner
{
	c_network_channel_owner *active;
	long key_index;
	long local;
	s_network_session_id id;
	byte key[16];
};

/* Each 0x528-byte channel serves one remote machine. Each set bit in owner_mask identifies
   a session using the channel. The connection index selects a 0xf8-byte record in
   g_link_connections. A channel without a connection uses NONE. */
struct s_network_observer_channel
{
	s_network_observer_channel()
	{
		*(long *)loss_samples = 0;
		*(long *)congestion_samples = 0;
	}

	long state;
	long time;
	byte flags;
	byte owner_mask;
	short attempts;
	long connection_index;
	long local_sequence;
	dword remote_id[9];
	dword owner_flags;
	long owner_index;
	long key_index;
	s_network_session_id id;
	XNKEY key;
	s_network_address_and_port address;
	long qos_handle;
	s_qos_result probe_metrics;
	long activity_start_time;
	long idle_start_time;
	long blocked_start_time;
	s_network_statistics statistics_sent;
	s_network_statistics statistics_received;
	byte loss_samples[0x110];
	byte congestion_samples[0x110];
	byte unknown470[0x48c - 0x470];
	bool active;
	byte unknown48d;
	bool has_callback;
	byte unknown48f[0x4a1 - 0x48f];
	bool budget_limited;
	byte unknown4a2[2];
	long sent_bytes;
	byte unknown4a8[0x4b0 - 0x4a8];
	long smoothed_delay;
	long smoothed_interval;
	byte unknown4b8[0x4c0 - 0x4b8];
	bool backoff;
	byte unknown4c1[0x4d8 - 0x4c1];
	long loss_penalty;
	long probe_state;
	long probe_reset_time;
	byte unknown4e4[0x4f0 - 0x4e4];
	long baseline_delay;
	byte unknown4f4[0x518 - 0x4f4];
	long constrained_cycles;
	long unconstrained_cycles;
	/* Each set bit marks a message type waiting for space in the stream. */
	unsigned __int64 message_mask;
};

/* These settings start at offset 0x14a0 in g_network_configuration.
   Timeouts are in milliseconds. The rates are fractions of the frame rate. */
struct s_network_observer_configuration
{
	byte unknown00[0x70];
	long host_send_idle_time;
	long recent_send_time;
	long reliable_send_recency_time;
	long acknowledgement_wait_time;
	long sustained_send_time;
	long receive_silence_time;
	long timeout88;
	long timeout8c;
	byte unknown90[0x9c - 0x90];
	long rate_count;
	real rates[(0xf8 - 0xa0) / 4];
	long statistics_interval;
	byte unknownfc[0x108 - 0xfc];
	long standard_payload_bytes;
	long callback_payload_bytes;
	real target_frame_fraction;
	byte unknown114[0x134 - 0x114];
	long initial_budget_reserve;
	long minimum_shared_budget;
	byte unknown13c[0x1ac - 0x13c];
	real qualifying_channel_fraction;
	long measurement_hold_time;
	long bandwidth_smoothing_shift;
};

/* A connection reports traffic and delivery to its listener and asks it when to send a packet. */
class c_link_connection_listener
{
public:
	virtual void packet_sent(long connection_index, long size, bool flag) {}
	virtual void connection_updated(long connection_index, long value) {}
	virtual void packet_received(long connection_index, long a, long size) {}
	virtual void connection_v03(long connection_index, bool a, bool b) {}
	virtual void connection_v04(long connection_index) {}

	/* The inputs a, b and c report ordinary data, priority data and a request for reliable
	   delivery, respectively. Returning false defers the packet. */
	virtual bool connection_v05(long connection_index, bool a, bool b, bool c, bool *send_reliable, bool *pad, long *capacity, long *voice_size, long voice_capacity, byte *voice_data) { return false; }
};

struct s_network_observer : public c_link_connection_listener
{
	/* A reduction cancels any pending bandwidth probe. With pass_on set, the observer
	   also tries to reduce the busiest channel's budget first. */
	void channel_reduce_bandwidth(long index, bool pass_on);
	void channel_advance_connection(long channel_index);
	s_network_observer();
	~s_network_observer();
	void packet_sent(long connection_index, long size, bool flag);
	void connection_updated(long connection_index, long value);
	void packet_received(long connection_index, long size, long delay);

	/* A lost packet counts toward both loss and congestion. A late reply counts only
	   toward congestion. */
	void connection_v03(long connection_index, bool received, bool flag);

	/* Returns true when a packet is due. Voice and stream data share 1,302 bytes.
	   The observer writes the voice data first, then reports the remaining stream
	   capacity in multiples of eight bytes and sets the reliability and padding flags. */
	bool connection_v05(long connection_index, bool ordinary, bool priority, bool reliable, bool *send_reliable, bool *pad, long *capacity, long *voice_size, long voice_capacity, byte *voice_data);

	void *packet_link;
	void *link;
	void *protocol_registry;
	s_network_observer_configuration *configuration;
	s_network_observer_owner owners[MAXIMUM_OBSERVER_OWNERS];
	byte unknowna4[4];
	s_network_observer_channel channels[MAXIMUM_OBSERVER_CHANNELS];
	byte bandwidth_control_enabled;
	byte estimate_is_reliable[3];
	long estimated_bandwidth;
	long peak_bandwidth;
	long smoothed_bandwidth;
	long period_start_time;
	byte is_unconstrained;
	byte unknown4e15[3];
	union
	{
		struct
		{
			long constrained_period_count;
			long unconstrained_period_count;
		};
		long counts4e18[2];
	};
	long budget_floor;
	long budget_ceiling;
	long total_budget;
	byte unknown4e2c[4];
	s_network_statistics statistics_sent;
	long budget_update_time;
	long budget_reduction_time;
	long clear_tick_count;
	long congested_tick_count;
	bool is_rate_limited;
	byte unknown4f19[3];
	long budget_channel_count;
	long channel_budget;
	real active_channel_rate;
	real inactive_channel_rate;
	long bandwidth_reset_time;
	long probe_update_time;
	long busiest_reduction_time;
	long cycle_start_time;
	bool cycle_reset_pending;
	bool undo_probes_pending;
	bool should_sample_ceiling;
};

/* Both readings use milliseconds and respect the fixed network time when it is in effect. */
long network_clock_now(void);
long network_clock_elapsed(long time);

void network_observer_set_owner_key(s_network_observer *observer, long owner, long key_index, const byte *key, const s_network_session_id *id, long local);

/* Looks up the owner's channel by connection index and returns NONE if there is no match. */
long network_observer_find_channel(s_network_observer *observer, long owner, long remote_index);
void network_observer_close_channel(s_network_observer *observer, long channel_index);

/* Both paths require a connection index. Out-of-band messages go to the remote address.
   Only in connection states above 2 do other messages clear the mark for their type
   and enter the unreliable stream. */
void network_observer_send_message(s_network_observer *observer, long owner, long channel_index, bool out_of_band, long message_type, long message_size, const void *message);

/* A true result tells the sender to wait. On an established connection, the sender
   waits below 4 KiB of free stream space, or below 12 KiB for a marked message type. */
bool network_observer_channel_ready(s_network_observer *observer, long owner, long channel_index, long message_type);
void network_observer_mark_message(s_network_observer *observer, long owner, long channel_index, long message_type);

/* A false result lets a peer accept a new host. It means the connection is not established
   or the last reliable send is recent and the acknowledgement timer has expired. */
bool network_observer_channel_timed_out(s_network_observer *observer, long owner, long channel_index);

struct s_network_session_list;

bool __fastcall link_connection_owner_active(s_link_connection *connection);

/* The bandwidth estimate needs both the peak and smoothed rates in bits per second. The ratio is the
   fraction of completed measurement periods that were unconstrained. */
bool __fastcall network_observer_get_bandwidth(
	s_network_observer *observer, long *value4e08, real *ratio, long *value4e0c);

/* An unset address returns zero. Status 1 means the connection is pending and 2 means it is ready. */
long __fastcall network_observer_channel_connect_status(s_network_observer *observer, long channel_index);

void __fastcall network_observer_dispose_channels(s_network_observer *observer);

/* With target set, the caller only asks whether voice routes to this member. Otherwise a successful lookup
   also reports how many bytes the queued voice needs. */
bool __fastcall network_observer_channel_has_voice(long channel_index, bool target, long *bandwidth);

/* A channel to or from the host gets a priority packet after the idle limit for reliable sends. Any owner
   can identify the channel as a host link. */
bool __fastcall network_observer_channel_has_host(s_network_observer *observer, long channel_index);

/* Owners share a channel when the full remote address matches. A new address gets a free slot or, if all
   slots are in use, the first channel that has lost all its owners. */
long __fastcall network_observer_attach_channel(
	s_network_observer *observer, long owner_index, const XNADDR *address);

/* The observer clears all channel slots and starts with bandwidth control disabled. */
bool __fastcall network_observer_initialize(
	s_network_observer *observer, void *unknown04, s_network_observer_configuration *configuration,
	void *unknown0c, void *link);

/* The shared budget starts at the estimated rate less a reserve, in units of 1,024 bits per second. Active
   channels get fresh limits on the next bandwidth update. */
void __fastcall network_observer_reset_bandwidth(s_network_observer *observer);

/* Active channels report round-trip delay in milliseconds, packets per second, bits delivered per second
   and the percentage of packets lost in the sample window. */
bool __fastcall network_observer_channel_get_quality(
	long index, s_network_observer *observer, long *delay, real *rate, long *received_rate,
	long *loss_percent);

/* The bandwidth tables allow up to 16 direct voice recipients. Voice mode 1 uses the active limit and
   modes 2 and 3 use the passive limit. */
void __fastcall network_observer_set_voice_capacities(s_network_observer *observer);

/* Before the network frees its connection pool, the observer releases the connections and keeps the
   channels so network_observer_recreate_connections can reconnect them. */
void __stdcall network_observer_dispose_connections(void *p);

/* An incoming handshake needs a channel with an owner for the remote machine. */
void __stdcall network_observer_answer_connect_request(
	void *unknown10, s_network_address_and_port const *address, void const *message);

/* Bit 0 requests a handshake once the address is ready and the configured delay has elapsed. */
void __fastcall network_observer_request_channel(s_network_observer *observer, long index);

/* Before the link sends this frame's packets, the observer retires unused channels, advances open
   connections and adjusts the limits for game traffic and voice. */
void __fastcall network_observer_update(s_network_observer *observer);

/* Once the connection pool is available again, each surviving channel gets a new link and resumes its
   connection attempts with the same remote machine. */
void __fastcall network_observer_recreate_connections(s_network_observer *observer);

extern s_network_session_list *g_session_channel_session_list;

#endif
