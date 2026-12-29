/* The party, the party being joined, the match and the simulation share one channel per remote machine.
   The observer connects the machines, tracks packet delivery and divides bandwidth between game and voice.
   s_network_observer_channel holds one connection's limits. s_network_observer holds shared limits.
   network_observer_update checks channels before each frame's sends. Budgets and trials run on timers.
   The declarations below also give access to the network clock and the session list used to find clock offsets. */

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

/* The simulation watcher follows the three session owners.
   The observer has one channel slot per link connection slot. A channel can outlive its connection. */
#define MAXIMUM_OBSERVER_OWNERS (k_network_session_count + 1)
#define MAXIMUM_OBSERVER_CHANNELS ((int)k_maximum_link_connections)

enum
{
	/* What each packet of a connection costs on the wire in addition to the voice and stream payload. VDP is the
	   console's protocol for carrying game data and voice together. */
	k_vdp_overhead_bytes = 45,
	k_observer_period_kind_count = 2     /* Constrained and unconstrained. */
};

/* An outgoing handshake waits for an address, a request and the scheduled attempt.
   Reconnection uses its own delays. An incoming request can open an owned channel
   without a local request. */
enum e_network_observer_channel_state
{
	_network_observer_channel_state_free,
	_network_observer_channel_state_closed,           /* waits for a retry or request */
	_network_observer_channel_state_find_address,
	_network_observer_channel_state_address_pending,  /* the transport connects the address */
	_network_observer_channel_state_address_ready,    /* waits until an owner requests the channel */
	_network_observer_channel_state_connect_wait,
	_network_observer_channel_state_connecting,
	_network_observer_channel_state_established,
	_network_observer_channel_state_reconnecting,
	_network_observer_channel_state_reconnect_wait
};

/* The connection and the quality of service lookup share the channel but finish independently. */
enum e_network_observer_channel_flags
{
	_network_observer_channel_requested_flag = 0x1,       /* a session has requested the connection */
	_network_observer_channel_connected_flag = 0x2,       /* the owners know of the connection */
	_network_observer_channel_was_connected_bit = 2,      /* use reconnect delays and ask an owner before retrying */
	_network_observer_channel_was_connected_flag = 1 << _network_observer_channel_was_connected_bit,
	_network_observer_channel_qos_done_flag = 0x8,        /* the quality of service (QoS) lookup has ended */
	_network_observer_channel_qos_valid_flag = 0x10       /* with a result */
};

/* A probe is a trial of a higher send limit. It shows whether delivery improves without too much extra delay. */
enum e_network_observer_probe_state
{
	_network_observer_probe_idle,
	_network_observer_probe_ready,
	_network_observer_probe_trial,
	_network_observer_probe_succeeded
};

struct s_network_message_gateway;
struct s_network_session_list;

/* The observer keeps one set of session credentials per owner. The watcher shares the sessions' channels. */
struct s_network_observer_owner
{
	c_network_channel_owner *channel_owner; /* Session or simulation watcher, null when unregistered. */
	long key_index;                  /* NONE disables address lookup through this owner. */
	long uses_local_addresses;       /* NONE until the owner first supplies a key. */
	s_session_id id;
	XNKEY key;
};
CHECK_SIZE(s_network_observer_owner, 0x24);

/* The observer keeps one channel per remote machine. Times and delays are in milliseconds.
   The send clock also counts video refreshes. Budgets are in bits per second and rates in packets per second.
   Burst limits count bytes in the reliable send window, including packets acknowledged ahead of a gap.
   s_observer_bandwidth_channel and s_channel_send_limits_view address parts of this record
   separately to match the original's code. */
struct s_network_observer_channel
{
	long state;                     /* e_network_observer_channel_state */
	long state_start_time;
	byte flags;                     /* e_network_observer_channel_flags */
	byte owner_mask;                /* One bit per owner using this channel. */
	short attempts;                 /* Index into the current retry schedule. */
	long connection_index;          /* Slot in g_link_connections, or NONE without a connection. */
	long local_sequence;            /* Last sequence reported to owners, or NONE after a disconnect. */
	XNADDR remote_address;          /* The other machine. Owners that give the same address share the channel. */
	dword failed_owner_mask;        /* The owners whose address or connection failed. An address search skips them. */
	long owner_index;               /* Address supplier, or NONE for an incoming address or no supplier yet. */
	long key_index;
	s_session_id id;
	XNKEY key;
	s_network_address_and_port address;

	long qos_handle;                /* NONE while no quality of service lookup is in flight. */
	s_qos_result qos_result;        /* Available with _network_observer_channel_qos_valid_flag. */

	long activity_start_time;       /* Start of sustained sending, used to detect a silent peer. */
	long idle_start_time;           /* The wait to retire an unowned channel or one denied a retry starts here. Zero means no wait. */
	long blocked_start_time;        /* Stays zero while an established connection has queued messages to drain. */
	s_network_statistics statistics_sent;     /* Reset on connection but counts nothing. packet_sent adds to the observer's own statistics_sent. */
	s_network_statistics statistics_received; /* Outgoing packets the other machine acknowledged. */
	s_network_samples loss_samples;
	s_network_samples congestion_samples;     /* Both late and lost packets count. */

	/* A timed send advances both clocks before the burst limit can defer the packet. */
	long send_clock_time;
	byte padding_before_send_clock_vblank_count[4];
	__int64 send_clock_vblank_count;

	/* A callback, queued voice or a trial on a wanted channel calls for a budget.
	   Measured channels then use their own limits. Otherwise the budget and burst are shared,
	   with a separate rate for voice alone. Host keepalives bypass these limits.
	   NONE means no budget or burst limit. A negative final rate skips the interval check.
	   Zero suppresses sending. */
	long shared_budget;
	real shared_rate;
	long shared_burst;

	/* Adding or removing the simulation callback or changing its active flag restarts ongoing measurement. */
	bool active;                    /* Bandwidth control is measuring this established connection. */
	bool wanted;                    /* An owner trusts the machine or voice routes to it. */
	bool has_callback;              /* The simulation uses the connection. */
	bool callback_active;           /* This machine runs the authoritative simulation. */
	bool callback_inactive;         /* A callback is present and inactive. */
	byte padding_before_budget[3];
	long budget;
	long burst;
	real rate;
	bool rate_limited;              /* The packet rate was below a target when the limits were last set. */
	bool budget_limited;            /* Some voice or client data did not fit. */
	bool burst_limited;             /* Pending packets cut or blocked a send this cycle. */
	byte padding_before_sent_bytes;

	/* Byte counts for the current measurement cycle. */
	long sent_bytes;
	long received_bytes;            /* Sent bytes acknowledged in this cycle. */

	/* Delay measurements and loss history carry over between cycles. */
	long stream_delay;              /* Round trip from the acknowledgment stream, or zero. */
	long smoothed_delay;            /* Average packet round trip. */
	long smoothed_interval;         /* Average time between acknowledgements. */
	long loss_count;
	dword loss_window;              /* Bit zero is the newest packet. A set bit means loss. */

	/* Packet loss can temporarily lower the limits. The channel saves the current limits for recovery.
	   Further cuts can also lower those saved limits. */
	bool backoff;
	byte padding_before_backoff_time[3];
	long backoff_time;
	long backoff_delay;
	long backoff_budget;
	long backoff_burst;
	real backoff_rate;
	long loss_penalty;              /* Falls by one per acknowledgment after recovery, to zero. */

	/* Trials of higher limits. The three times start at NONE until the corresponding event occurs. */
	long probe_state;               /* e_network_observer_probe_state */
	long probe_reset_time;
	long sample_time;               /* Most recent acknowledgement. */
	long probe_time;                /* Last opportunity to try higher limits. */
	long probe_failures;
	long baseline_delay;            /* Round trip used to judge trials. Repeated failures can raise it. */
	bool probe_pending;             /* The saved limits can still be restored. */
	byte padding_before_saved_budget[3];
	long saved_budget;
	long saved_burst;
	real saved_rate;
	long probe_delay;               /* Smoothed round trip before the trial. */
	long probe_received_rate;       /* Delivery before the trial, in bits per second. */

	/* These flags keep later cycles constrained, even without traffic,
	   until a trial starts or measurement restarts. */
	bool probe_budget_limited;
	bool probe_rate_limited;
	bool probe_burst_limited;
	byte padding_before_measured_sent_rate;

	/* Measured traffic in bits per second. Only acknowledged bytes count toward delivery. */
	long measured_sent_rate;
	long measured_received_rate;
	long constrained_cycles;
	long unconstrained_cycles;

	/* One bit per message type that an owner had to defer. A new attempt then needs more free space.
	   Queuing a message of the type on the connection's stream clears its bit. */
	unsigned __int64 deferred_message_mask;

	s_network_observer_channel()
	{
		loss_samples.count = 0;
		congestion_samples.count = 0;
	}
};
CHECK_SIZE(s_network_observer_channel, 0x528);
CHECK_OFFSET(s_network_observer_channel, loss_samples, 0x250);
CHECK_OFFSET(s_network_observer_channel, send_clock_time, 0x470);
CHECK_OFFSET(s_network_observer_channel, shared_budget, 0x480);
CHECK_OFFSET(s_network_observer_channel, active, 0x48c);
CHECK_OFFSET(s_network_observer_channel, sent_bytes, 0x4a4);
CHECK_OFFSET(s_network_observer_channel, probe_state, 0x4dc);
CHECK_OFFSET(s_network_observer_channel, probe_pending, 0x4f4);
CHECK_OFFSET(s_network_observer_channel, deferred_message_mask, 0x520);

/* The sessions share one observer. It sets a common budget and coordinates trials
   across channels so a cut on one channel can cancel measurements on the others. Times are in milliseconds. */
struct s_network_observer : public c_connection_owner
{
	void *packet_link;              /* Kept but never read, like the registry of message types below. */
	s_network_message_gateway *out_of_band_sender; /* For messages outside a connection. */
	void *protocol_registry;
	s_network_observer_configuration *configuration;
	s_network_observer_owner owners[MAXIMUM_OBSERVER_OWNERS];
	byte padding_before_channels[4];
	s_network_observer_channel channels[MAXIMUM_OBSERVER_CHANNELS];

	/* Upload estimates in bits per second. Peak and smoothed rates reset to NONE. */
	byte bandwidth_control_enabled;
	byte estimate_is_reliable[3];   /* Only the first byte is used. A reliable estimate allows a larger share. */
	long estimated_bandwidth;
	long peak_bandwidth;
	long smoothed_bandwidth;
	long period_start_time;         /* NONE until a measurement period starts. */
	byte is_unconstrained;
	byte padding_before_period_counts[3];
	union
	{
		struct
		{
			long constrained_period_count;
			long unconstrained_period_count;
		};
		long period_counts[k_observer_period_kind_count]; /* Indexed by is_unconstrained. */
	};

	/* Floor, ceiling and total are in units of 1,024 bits per second. */
	long budget_floor;
	long budget_ceiling;
	long total_budget;
	byte padding_before_statistics_sent[4];
	s_network_statistics statistics_sent;
	long budget_update_time;
	long budget_reduction_time;
	long clear_tick_count;
	long congested_tick_count;
	bool is_rate_limited;
	byte padding_before_budget_channel_count[3];
	long budget_channel_count;      /* Last nonzero count of established channels with a simulation callback. */
	long channel_budget;            /* Share in bits per second, or NONE for no limit. */
	real active_channel_rate;       /* Packets per second with an active callback. */
	real inactive_channel_rate;     /* Inactive callback rate, capped at half the frame rate under bandwidth control. */

	long bandwidth_reset_time;
	long probe_update_time;
	long busiest_reduction_time;
	long cycle_start_time;          /* NONE before the first measurement cycle. */
	bool cycle_reset_pending;
	bool undo_probes_pending;
	bool should_sample_sent_rate;     /* Sample the total send rate after a cut with pass_on set. */
	byte padding_before_probe_count;
	long probe_count;                /* Trials started in this round. */
	long probe_limit;

	/* Cancels the trial and cuts the budget subject to its floor, including recovery limits.
	   With pass_on set, first tries to cut the busiest channel and requests a total send rate sample.
	   The next cycle update undoes other channels' trials. */
	void channel_reduce_bandwidth(long channel_index, bool pass_on);

	/* Advances address lookup or the handshake when due if a connection slot exists.
	   An attempt needs one owner's approval if the attempt count is nonzero or the channel has been connected. */
	void channel_advance_connection(long channel_index);

	s_network_observer();
	~s_network_observer();

	/* Counts outgoing bytes. Active channels also count them this cycle
	   and treat deferred client data as a budget limit. */
	void packet_sent(long connection_index, long size, bool client_deferred_data);

	/* Looks up the channel for an incoming packet and discards the result.
	   Only acknowledgments contribute to the delivery statistics. */
	void packet_arrived(long connection_index, long size);

	/* Counts acknowledged bytes for this channel. Active channels also count them
	   this cycle and sample the round trip in milliseconds. */
	void packet_acknowledged(long connection_index, long size, long delay);

	/* Records loss and congestion. Set late for both lost packets and late replies.
	   Loss can temporarily lower an active channel's send limits. */
	void packet_retired(long connection_index, bool delivered, bool late);

	/* Returns true if the connection can send now. It is defined in network_observer_packet_pacing.cpp.
	   Clients report ordinary and priority data separately and can also ask for reliable delivery.
	   On success, writes voice first, reports voice size and remaining stream capacity in bytes,
	   and says whether to send reliably and whether to pad. Capacity is a multiple of eight. */
	bool build_packet(long connection_index, bool ordinary, bool priority, bool reliable,
		bool *send_reliable, bool *pad, long *capacity, long *voice_size,
		long voice_capacity, void *voice_data);
};
CHECK_SIZE(s_network_observer, 0x4f48);

/* The session clock uses the startup list to find each session's clock offset. */
extern s_network_session_list *g_session_channel_session_list;

/* Returns network time in milliseconds. Everything in one network step of the main loop shares a timestamp
   while g_network_time_is_fixed is set. Otherwise the clock follows the system tick count.
   Loading screens also fix the clock during network updates. */
long network_clock_now(void);
/* Returns the milliseconds since start_time on the same clock. */
long network_clock_elapsed(long start_time);

/* Stores an owner's session key and address mode. A key index of NONE disables lookup but keeps the saved key
   and ID. */
void network_observer_set_owner_key(s_network_observer *observer, long owner, long key_index,
	const byte *key, const s_session_id *id, long uses_local_addresses);

/* Looks up the owner's channel by connection index and returns NONE if there is no match. */
long network_observer_find_channel(s_network_observer *observer, long owner, long connection_index);

/* Closes an open connection on request. The observer keeps the channel slot. */
void network_observer_close_channel(s_network_observer *observer, long channel_index);

/* Queues a message of message_size bytes for the remote machine. Out-of-band messages go through the message
   gateway, outside the connection, and before the handshake can use an address from the owner's session key.
   Others go to the message stream of an open connection and clear the type's mark. Both paths need a connection
   slot. Without an address the observer skips the gateway call. The stream needs an open connection. */
void network_observer_send_message(s_network_observer *observer, long owner, long channel_index,
	bool out_of_band, long message_type, long message_size, const void *message);

/* Tells the sender whether to defer a message of this type. It waits below 4 KiB of free stream space, or below
   12 KiB for a message type that network_observer_mark_message has marked as deferred. Without an established
   connection the result is false. This function and the next two ignore owner. All owners share the channel's marks. */
bool network_observer_channel_must_wait(
	s_network_observer *observer, long owner, long channel_index, long message_type);

/* Marks this message type for the higher retry threshold if the link is established. */
void network_observer_mark_message(
	s_network_observer *observer, long owner, long channel_index, long message_type);

/* Tells whether the remote machine still answers. The result is false without an established connection, or if
   there was a recent attempt to send a reliable packet but no acknowledgment for acknowledgement_wait_time.
   A false result lets a peer accept a new host. */
bool network_observer_channel_is_responsive(s_network_observer *observer, long owner, long channel_index);

/* Returns true if the connection has an active simulation callback.
   The machine that runs the authoritative simulation sets the callback's active flag. */
bool __fastcall link_connection_has_active_callback(s_link_connection *connection);

/* Gives the measured upload of this machine: the peak and smoothed rates in bits per second and the fraction of
   measurement periods that were unconstrained. Returns false and writes nothing until both rates and a completed
   period exist. An active channel qualifies if it meets its packet rate targets and either its budget holds no
   data back or delivery reaches the configured minimum. A period ends when the qualifying share of the active
   channels has stayed above the threshold, or at or below it, for the configured time. Only the former is
   unconstrained. Skipped tests leave the timer running. */
bool __fastcall network_observer_get_bandwidth(
	s_network_observer *observer, long *peak_bandwidth, real *unconstrained_fraction, long *smoothed_bandwidth);

/* Returns the address's e_transport_connect_status. An unset address is idle. */
long __fastcall network_observer_channel_connect_status(s_network_observer *observer, long channel_index);

/* Releases connections and quality of service lookups in flight, then clears the registered owners. */
void __fastcall network_observer_dispose_channels(s_network_observer *observer);

/* Tells whether voice waits to be sent to the channel's machine. On success, writes the number of bytes it needs.
   With test_route set, checks instead whether the machine is a direct voice destination and leaves
   voice_bytes_needed untouched. A relay counts every member as a destination.
   The result is false if the machine is no member of the session that voice follows. */
bool __fastcall network_observer_channel_has_voice(long channel_index, bool test_route, long *voice_bytes_needed);

/* Returns true when a gap in reliable sends calls for a packet to keep the connection open.
   The connection must have reached the establishing state and at least one owner must accept the channel.
   A live session accepts links to or from its host. The simulation watcher accepts every channel it owns. */
bool __fastcall network_observer_channel_needs_host_keepalive(s_network_observer *observer, long channel_index);

/* Adds the owner to the channel matching the full remote address and returns its index.
   A connected channel immediately tells the owner its sequence number. A new address needs
   a new connection and a channel slot, either a free one or the first without owners.
   Returns NONE if one of them is unavailable. */
long __fastcall network_observer_attach_channel(
	s_network_observer *observer, long owner_index, const XNADDR *address);

/* Keeps the pointers to the packet link, the settings, the registry of message types and the message gateway.
   Clears owners and channels, disables bandwidth control and returns true. */
bool __fastcall network_observer_initialize(
	s_network_observer *observer, void *packet_link, s_network_observer_configuration *configuration,
	void *protocol_registry, s_network_message_gateway *out_of_band_sender);

/* Resets measurements and sets the shared budget to the estimate less a reserve,
   subject to the configured floor. Preserves the bandwidth control setting.
   Shared channel limits change at the next scheduled budget update. */
void __fastcall network_observer_reset_bandwidth(s_network_observer *observer);

/* Returns true and writes the quality measurements for an active channel.
   These are the smoothed round-trip delay in milliseconds, the rate limit in packets per second,
   delivery in bits per second as last saved, zero before the first measurement, and loss as an integer percent.
   An invalid or inactive channel returns false without writing outputs. */
bool __fastcall network_observer_channel_get_quality(
	long channel_index, s_network_observer *observer, long *delay, real *rate, long *received_rate,
	long *loss_percent);

/* Sets how many machines can receive voice directly, up to 16, from the bandwidth estimate. Play and the lobby
   have separate limits. Nothing happens unless voice is initialized. */
void __fastcall network_observer_set_voice_capacities(s_network_observer *observer);

/* Releases the connections before the network frees its connection pool, but keeps the channels so that
   network_observer_recreate_connections can reconnect them. */
void __stdcall network_observer_dispose_connections(void *context);

/* Accepts a connection request from a connected remote address matching an owned channel
   if the flags are valid and exclude loopback. A change of host address or a change to a known
   remote sequence number replaces an open connection. A refusal echoes the attempt's sequence number. */
void __stdcall network_observer_answer_connect_request(
	void *observer_pointer, s_network_address_and_port const *address, void const *message);

/* Requests a connection if the channel has a connection slot. A closed channel restarts
   its address search with zero attempts and still skips owners whose addresses failed.
   The handshake starts as soon as the address and retry schedule allow. */
void __fastcall network_observer_request_channel(s_network_observer *observer, long channel_index);

/* Updates the observer before the frame's sends. Retires unused channels, advances
   connections, checks for silent peers, measures the quality of service of new channels and adjusts send limits
   and voice routing. */
void __fastcall network_observer_update(s_network_observer *observer);

/* Gives each surviving channel a new connection and resumes its retry schedule.
   If no connection is free, the channel closes and cannot retry without a connection slot. */
void __fastcall network_observer_recreate_connections(s_network_observer *observer);

#endif
