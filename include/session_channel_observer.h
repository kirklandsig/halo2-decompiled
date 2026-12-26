/* Up to four sessions share the network observer's fifteen channels to remote machines.
   The observer tracks delivery and delay on each connection and divides the available
   bandwidth between game messages and voice. */

#ifndef SESSION_CHANNEL_OBSERVER_H
#define SESSION_CHANNEL_OBSERVER_H

#include "base_definitions.h"
#include "network_observer_configuration.h"
#include "network_address_checks.h"
#include "link_connection.h"
#include "network_channel_owner.h"
#include "network_session_records.h"
#include "network_traffic_samples.h"
#include "network_qos.h"
#include <xtl.h>

#define MAXIMUM_OBSERVER_OWNERS 4
#define MAXIMUM_OBSERVER_CHANNELS 15

/* What a packet costs on the network besides its payload. */
enum { k_packet_overhead_bytes = 45 };

/* How far a channel's connection to its remote machine is. The observer waits between two tries,
   first for the machine's address and then for the handshake. */
enum e_network_observer_channel_state
{
	_network_observer_channel_state_free,
	_network_observer_channel_state_closed,           /* gave up until the retry time or a new request */
	_network_observer_channel_state_find_address,
	_network_observer_channel_state_address_pending,  /* the transport connects the address */
	_network_observer_channel_state_address_ready,    /* waits until an owner requests the channel */
	_network_observer_channel_state_connect_wait,
	_network_observer_channel_state_connecting,
	_network_observer_channel_state_established,
	_network_observer_channel_state_reconnecting,
	_network_observer_channel_state_reconnect_wait
};

/* Each 0x24-byte owner record holds the session ID and the session key registered
   with the transport. A key_index of NONE disables address lookup for this owner. */
struct s_network_observer_owner
{
	c_network_channel_owner *active;
	long key_index;
	long local;
	s_session_id id;
	byte key[16];
};

/* What a channel remembers of its connection. */
enum e_network_observer_channel_flags
{
	_network_observer_channel_requested_flag = 0x1,      /* a session wants the connection */
	_network_observer_channel_connected_flag = 0x2,      /* the owners know of the connection */
	_network_observer_channel_was_connected_bit = 2,   /* use the reconnection delays */
	_network_observer_channel_was_connected_flag = 1 << _network_observer_channel_was_connected_bit,
	_network_observer_channel_probed_flag = 0x8,         /* the quality probe has ended */
	_network_observer_channel_probe_valid_flag = 0x10    /* with a result */
};

/* Where a channel is in raising its send limits. A trial raises one of them and is judged by what the other
   machine then receives and by the delay. */
enum e_network_observer_probe_state
{
	_network_observer_probe_idle,
	_network_observer_probe_ready,
	_network_observer_probe_trial,
	_network_observer_probe_succeeded
};

/* Each 0x528-byte channel serves one remote machine. Each set bit in owner_mask identifies
   a session using the channel. The connection index selects a 0xf8-byte record in
   g_link_connections. A channel without a connection uses NONE.

   A budget is in bits per second, a burst in bytes that may be on their way, and a rate in packets per
   second. All times are in milliseconds. */
struct s_network_observer_channel
{
	s_network_observer_channel()
	{
		loss_samples.count = 0;
		congestion_samples.count = 0;
	}

	long state;                     /* an e_network_observer_channel_state */
	long time;                      /* when the state changed */
	byte flags;                     /* e_network_observer_channel_flags */
	byte owner_mask;
	short attempts;
	long connection_index;
	long local_sequence;
	dword remote_id[9];
	dword owner_flags;              /* the owners whose address did not work */
	long owner_index;
	long key_index;
	s_session_id id;
	XNKEY key;
	s_network_address_and_port address;
	long qos_handle;
	s_qos_result probe_metrics;
	long activity_start_time;
	long idle_start_time;
	long blocked_start_time;
	s_network_statistics statistics_sent;
	s_network_statistics statistics_received;
	s_network_samples loss_samples;
	s_network_samples congestion_samples;

	/* When the last packet went out, by the clock and by the count of screen refreshes. */
	long last_send_time;
	byte unknown474[4];
	__int64 last_send_vblank_count;

	/* The channel's share of the common budget, or NONE. It holds until the channel has limits of its own. */
	long shared_budget;
	real shared_rate;
	long shared_burst;

	/* Active channels measure and adjust their limits themselves. The rest of the record is for them. */
	bool active;
	bool wanted;                    /* an owner trusts the machine, or voice goes through it */
	bool has_callback;              /* the simulation uses the connection */
	bool callback_active;           /* with this machine as the authority */
	bool callback_inactive;
	byte unknown491[3];
	long budget;
	long burst;
	real rate;
	bool rate_limited;              /* the last three limits held traffic back */
	bool budget_limited;
	bool burst_limited;
	byte unknown4a3;

	/* The current measurement cycle. */
	long sent_bytes;
	long received_bytes;
	long stream_delay;
	long smoothed_delay;
	long smoothed_interval;
	long loss_count;
	dword loss_window;              /* a bit for each packet, set if it was lost */

	/* After losses the limits drop for a while, and these come back. */
	bool backoff;
	byte unknown4c1[3];
	long backoff_time;
	long backoff_delay;
	long backoff_budget;
	long backoff_burst;
	real backoff_rate;
	long loss_penalty;

	/* The trials of higher limits, and the limits to return to if one fails. */
	long probe_state;               /* an e_network_observer_probe_state */
	long probe_reset_time;
	long sample_time;
	long probe_time;
	long probe_failures;
	long baseline_delay;
	bool probe_pending;
	byte unknown4f5[3];
	long saved_budget;
	long saved_burst;
	real saved_rate;
	long probe_delay;
	long probe_received_rate;
	bool probe_budget_limited;
	bool probe_rate_limited;
	bool probe_burst_limited;
	byte unknown50f;
	long measured_sent_rate;
	long measured_received_rate;
	long constrained_cycles;
	long unconstrained_cycles;
	/* Each set bit marks a message type waiting for space in the stream. */
	unsigned __int64 message_mask;
};
CHECK_SIZE(s_network_observer_channel, 0x528);
CHECK_OFFSET(s_network_observer_channel, loss_samples, 0x250);
CHECK_OFFSET(s_network_observer_channel, last_send_time, 0x470);
CHECK_OFFSET(s_network_observer_channel, shared_budget, 0x480);
CHECK_OFFSET(s_network_observer_channel, active, 0x48c);
CHECK_OFFSET(s_network_observer_channel, sent_bytes, 0x4a4);
CHECK_OFFSET(s_network_observer_channel, probe_state, 0x4dc);
CHECK_OFFSET(s_network_observer_channel, probe_pending, 0x4f4);
CHECK_OFFSET(s_network_observer_channel, message_mask, 0x520);

struct s_network_observer : public c_connection_owner
{
	/* A reduction cancels any pending bandwidth probe. With pass_on set, the observer
	   also tries to reduce the busiest channel's budget first. */
	void channel_reduce_bandwidth(long index, bool pass_on);
	void channel_advance_connection(long channel_index);
	s_network_observer();
	~s_network_observer();
	void packet_sent(long connection_index, long size, bool client_wrote);
	void packet_arrived(long connection_index, long size);
	void packet_acknowledged(long connection_index, long size, long delay);
	void packet_retired(long connection_index, bool delivered, bool late);

	/* Writes the voice data first, then reports the remaining stream capacity in multiples of eight bytes. */
	bool build_packet(long connection_index, bool ordinary, bool priority, bool reliable,
		bool *send_reliable, bool *pad, long *capacity, long *voice_size, long voice_capacity, void *voice_data);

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
		long period_counts[2];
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
	byte unknown4f3f;
	long probe_count;                /* of trials in this round */
	long probe_limit;
};

/* Both readings use milliseconds and respect the fixed network time when it is in effect. */
long network_clock_now(void);
long network_clock_elapsed(long time);

void network_observer_set_owner_key(s_network_observer *observer, long owner, long key_index, const byte *key, const s_session_id *id, long local);

/* Looks up the owner's channel by connection index and returns NONE if there is no match. */
long network_observer_find_channel(s_network_observer *observer, long owner, long connection_index);
void network_observer_close_channel(s_network_observer *observer, long channel_index);

/* Both paths require a connection index. Out-of-band messages go to the remote address.
   While the connection is opening or established, other messages clear the waiting mark
   for their type and enter the message stream. */
void network_observer_send_message(s_network_observer *observer, long owner, long channel_index, bool out_of_band, long message_type, long message_size, const void *message);

/* A true result tells the sender to wait. On an established connection, the sender
   waits below 4 KiB of free stream space, or below 12 KiB for a marked message type. */
bool network_observer_channel_must_wait(s_network_observer *observer, long owner, long channel_index, long message_type);
void network_observer_mark_message(s_network_observer *observer, long owner, long channel_index, long message_type);

/* A false result lets a peer accept a new host. It means the connection is not established
   or the last reliable send is recent and the acknowledgement timer has expired. */
bool network_observer_channel_is_responsive(s_network_observer *observer, long owner, long channel_index);

struct s_network_session_list;

bool __fastcall link_connection_owner_active(s_link_connection *connection);

/* The bandwidth estimate needs both the peak and smoothed rates in bits per second. The ratio is the
   fraction of completed measurement periods that were unconstrained. */
bool __fastcall network_observer_get_bandwidth(
	s_network_observer *observer, long *peak_bandwidth, real *unconstrained_fraction, long *smoothed_bandwidth);

/* Returns an e_transport_connect_status. An unset address is idle. */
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
	s_network_observer *observer, void *packet_link, s_network_observer_configuration *configuration,
	void *protocol_registry, void *out_of_band_sender);

/* The shared budget starts at the estimated rate less a reserve, in units of 1,024 bits per second. Active
   channels get fresh limits on the next bandwidth update. */
void __fastcall network_observer_reset_bandwidth(s_network_observer *observer);

/* Active channels report round-trip delay in milliseconds, packets per second, bits delivered per second
   and the percentage of packets lost in the sample window. */
bool __fastcall network_observer_channel_get_quality(
	long index, s_network_observer *observer, long *delay, real *rate, long *received_rate,
	long *loss_percent);

/* The bandwidth tables allow up to 16 direct voice recipients. In a running game the active limit counts,
   outside one the passive limit. */
void __fastcall network_observer_set_voice_capacities(s_network_observer *observer);

/* Before the network frees its connection pool, the observer releases the connections and keeps the
   channels so network_observer_recreate_connections can reconnect them. */
void __stdcall network_observer_dispose_connections(void *context);

/* An incoming handshake needs a channel with an owner for the remote machine. */
void __stdcall network_observer_answer_connect_request(
	void *observer_pointer, s_network_address_and_port const *address, void const *message);

/* The handshake starts once the address is ready and the configured delay has elapsed. */
void __fastcall network_observer_request_channel(s_network_observer *observer, long index);

/* Before the link sends this frame's packets, the observer retires unused channels, advances open
   connections and adjusts the limits for game traffic and voice. */
void __fastcall network_observer_update(s_network_observer *observer);

/* Once the connection pool is available again, each surviving channel gets a new link and resumes its
   connection attempts with the same remote machine. */
void __fastcall network_observer_recreate_connections(s_network_observer *observer);

extern s_network_session_list *g_session_channel_session_list;

#endif
