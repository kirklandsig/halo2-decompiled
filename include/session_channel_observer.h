/* The party, the party being joined, the match and the simulation share one channel per remote machine.
   The network observer connects those machines, tracks packet delivery and divides the available
   bandwidth between game traffic and voice.
   Start with s_network_observer_channel for one machine's connection and send limits.
   s_network_observer holds the shared limits. network_observer_update runs both once per frame.
   The declarations after s_network_observer also give access to the network clock and the session
   list used to find clock offsets. */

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

/* The simulation watcher follows the three session owners. Each channel needs one link connection. */
#define MAXIMUM_OBSERVER_OWNERS (k_network_session_count + 1)
#define MAXIMUM_OBSERVER_CHANNELS ((int)k_maximum_link_connections)

enum
{
	k_packet_overhead_bytes = 45,        /* In addition to the voice and stream payload. */
	k_observer_period_kind_count = 2     /* Constrained and unconstrained. */
};

/* The observer looks up a remote address, waits for an owner to request the channel and starts
   the handshake. A lost connection has its own retry schedule. */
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

/* The connection and the quality probe share the channel but finish independently. */
enum e_network_observer_channel_flags
{
	_network_observer_channel_requested_flag = 0x1,       /* a session wants the connection */
	_network_observer_channel_connected_flag = 0x2,       /* the owners know of the connection */
	_network_observer_channel_was_connected_bit = 2,      /* use the reconnection delays */
	_network_observer_channel_was_connected_flag = 1 << _network_observer_channel_was_connected_bit,
	_network_observer_channel_probed_flag = 0x8,          /* the quality probe has ended */
	_network_observer_channel_probe_valid_flag = 0x10     /* with a result */
};

/* A bandwidth trial raises a send limit and checks whether delivery improves without too much extra delay. */
enum e_network_observer_probe_state
{
	_network_observer_probe_idle,
	_network_observer_probe_ready,
	_network_observer_probe_trial,
	_network_observer_probe_succeeded
};

struct s_network_session_list;

/* The observer keeps one set of session credentials per owner. The watcher shares the sessions' channels. */
struct s_network_observer_owner
{
	c_network_channel_owner *active; /* Session or simulation watcher, null when unregistered. */
	long key_index;                  /* NONE disables address lookup through this owner. */
	long local;                      /* Whether the session uses local addresses. */
	s_session_id id;
	byte key[sizeof(XNKEY)];
};
CHECK_SIZE(s_network_observer_owner, 0x24);

/* The observer keeps one channel per remote machine. Times and delays are in milliseconds.
   Budgets are in bits per second, burst limits in bytes awaiting acknowledgement and packet rates
   in packets per second. s_observer_bandwidth_channel and s_channel_send_limits_view
   address parts of this record separately to match the original's code. */
struct s_network_observer_channel
{
	long state;                     /* e_network_observer_channel_state */
	long time;                      /* When the state changed. */
	byte flags;                     /* e_network_observer_channel_flags */
	byte owner_mask;                /* One bit per owner using this channel. */
	short attempts;                 /* Index into the current retry schedule. */
	long connection_index;          /* Slot in g_link_connections, or NONE without a connection. */
	long local_sequence;            /* Last sequence reported to owners, or NONE after a disconnect. */
	dword remote_id[sizeof(XNADDR) / sizeof(dword)]; /* Full address used to match owners to this channel. */
	dword owner_flags;              /* Bits for owners whose addresses failed. */
	long owner_index;               /* Who supplied the address, or NONE for an incoming connection. */
	long key_index;
	s_session_id id;
	XNKEY key;
	s_network_address_and_port address;

	long qos_handle;                /* NONE while no quality probe is in flight. */
	s_qos_result probe_metrics;     /* Available with _network_observer_channel_probe_valid_flag. */

	long activity_start_time;       /* Start of sustained sending, used to detect a silent peer. */
	long idle_start_time;           /* Start of the wait to retire the channel, or zero. */
	long blocked_start_time;        /* Zero while the connection drains queued messages. */
	s_network_statistics statistics_sent;     /* Reset on connection. packet_sent counts sends on the observer. */
	s_network_statistics statistics_received; /* Outgoing packets the other machine acknowledged. */
	s_network_samples loss_samples;
	s_network_samples congestion_samples;     /* Both late and lost packets count. */

	/* A timed send advances both clocks before the burst limit can defer the packet. */
	long send_clock_time;
	byte unknown474[4];
	__int64 send_clock_vblank_count;

	/* Shared limits apply before a channel gets its own budget. NONE means no budget or burst limit.
	   A negative packet rate allows an immediate send. Zero suppresses sending. */
	long shared_budget;
	real shared_rate;
	long shared_burst;

	/* Adding or removing the simulation callback or changing its active flag restarts measurement. */
	bool active;                    /* Bandwidth control is measuring this established connection. */
	bool wanted;                    /* An owner trusts the machine or voice routes to it. */
	bool has_callback;              /* The simulation uses the connection. */
	bool callback_active;           /* This machine runs the authoritative simulation. */
	bool callback_inactive;         /* A callback is present and inactive. */
	byte unknown491[3];
	long budget;
	long burst;
	real rate;
	bool rate_limited;              /* The packet rate fell below its target when the limits were last set. */
	bool budget_limited;            /* Some voice or client data did not fit. */
	bool burst_limited;             /* Pending packets reduced the room for this one. */
	byte unknown4a3;

	/* Byte counts for the current measurement cycle. */
	long sent_bytes;
	long received_bytes;            /* Sent bytes acknowledged in this cycle. */

	/* Delay measurements and loss history carry over between cycles. */
	long stream_delay;              /* Round trip from the acknowledgment stream, or zero. */
	long smoothed_delay;            /* Average packet round trip. */
	long smoothed_interval;         /* Average time between acknowledgements. */
	long loss_count;
	dword loss_window;              /* Bit zero is the newest packet. A set bit means loss. */

	/* Loss temporarily lowers the limits. The channel saves the limits it will restore on recovery. */
	bool backoff;
	byte unknown4c1[3];
	long backoff_time;
	long backoff_delay;
	long backoff_budget;
	long backoff_burst;
	real backoff_rate;
	long loss_penalty;              /* Falls by one per acknowledgement after recovery. */

	/* Trials of higher limits. The three times start at NONE until the corresponding event occurs. */
	long probe_state;               /* e_network_observer_probe_state */
	long probe_reset_time;
	long sample_time;               /* Most recent acknowledgement. */
	long probe_time;                /* Last opportunity to try higher limits. */
	long probe_failures;
	long baseline_delay;            /* Round trip used to judge trials. Repeated failures can raise it. */
	bool probe_pending;             /* The saved limits can still be restored. */
	byte unknown4f5[3];
	long saved_budget;
	long saved_burst;
	real saved_rate;
	long probe_delay;               /* Smoothed round trip before the trial. */
	long probe_received_rate;       /* Delivery before the trial, in bits per second. */

	/* Each flag stays set until the next trial so later cycles still count as constrained. */
	bool probe_budget_limited;
	bool probe_rate_limited;
	bool probe_burst_limited;
	byte unknown50f;

	/* Measured traffic in bits per second. Only acknowledged bytes count toward delivery. */
	long measured_sent_rate;
	long measured_received_rate;
	long constrained_cycles;
	long unconstrained_cycles;

	/* Each set bit marks a message type waiting for space in the stream. */
	unsigned __int64 message_mask;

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
CHECK_OFFSET(s_network_observer_channel, message_mask, 0x520);

/* The sessions share one observer. It sets a common budget and coordinates trials
   across channels so a cut on one channel can cancel measurements on the others. Times are in milliseconds. */
struct s_network_observer : public c_connection_owner
{
	void *packet_link;
	void *link;                     /* Gateway for messages sent outside the stream. */
	void *protocol_registry;
	s_network_observer_configuration *configuration;
	s_network_observer_owner owners[MAXIMUM_OBSERVER_OWNERS];
	byte unknowna4[4];
	s_network_observer_channel channels[MAXIMUM_OBSERVER_CHANNELS];

	/* Upload estimates in bits per second. Peak and smoothed rates start at NONE. */
	byte bandwidth_control_enabled;
	byte estimate_is_reliable[3];   /* Only the first byte is used. A reliable estimate allows a larger share. */
	long estimated_bandwidth;
	long peak_bandwidth;
	long smoothed_bandwidth;
	long period_start_time;         /* NONE until a measurement period starts. */
	byte is_unconstrained;
	byte unknown4e15[3];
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
	byte unknown4e2c[4];
	s_network_statistics statistics_sent;
	long budget_update_time;
	long budget_reduction_time;
	long clear_tick_count;
	long congested_tick_count;
	bool is_rate_limited;
	byte unknown4f19[3];
	long budget_channel_count;      /* Last nonzero count of established channels with a simulation callback. */
	long channel_budget;            /* Share in bits per second, or NONE for no limit. */
	real active_channel_rate;       /* Packets per second with an active callback. */
	real inactive_channel_rate;     /* With an inactive callback, at most one packet every two frames. */

	long bandwidth_reset_time;
	long probe_update_time;
	long busiest_reduction_time;
	long cycle_start_time;          /* NONE before the first measurement cycle. */
	bool cycle_reset_pending;
	bool undo_probes_pending;
	bool should_sample_sent_rate;     /* Use the total send rate after a shared cut. */
	byte unknown4f3f;
	long probe_count;                /* Trials started in this round. */
	long probe_limit;

	/* Cancel this channel's trial and cut its budget. With pass_on set, try to cut the busiest channel first. */
	void channel_reduce_bandwidth(long channel_index, bool pass_on);

	/* Retry address lookup or the handshake when due. A channel without a connection slot waits. */
	void channel_advance_connection(long channel_index);

	s_network_observer();
	~s_network_observer();

	/* Count outgoing bytes. On an active channel, deferred client data means the budget was too small. */
	void packet_sent(long connection_index, long size, bool client_deferred_data);

	/* Looks up the channel for an incoming packet and discards the result.
	   Only acknowledgments contribute to the delivery statistics. */
	void packet_arrived(long connection_index, long size);

	/* Count acknowledged bytes for every channel. On an active channel, also add them to the current
	   cycle and sample the round trip in milliseconds. */
	void packet_acknowledged(long connection_index, long size, long delay);

	/* Records whether the peer received the packet and whether the reply was late.
	   Loss can temporarily lower the send limits. Both loss and late replies count toward congestion. */
	void packet_retired(long connection_index, bool delivered, bool late);

	/* Returns true when the connection can send a packet now, or false if it must wait.
	   Clients report ordinary and priority data separately and can also request reliable delivery.
	   On success, this writes voice first, reports the voice size and remaining stream capacity
	   in bytes, and says whether to send reliably and whether to pad.
	   Stream capacity is a multiple of eight. */
	bool build_packet(long connection_index, bool ordinary, bool priority, bool reliable,
		bool *send_reliable, bool *pad, long *capacity, long *voice_size,
		long voice_capacity, void *voice_data);
};
CHECK_SIZE(s_network_observer, 0x4f48);

/* The session clock uses the startup list to find each session's clock offset. */
extern s_network_session_list *g_session_channel_session_list;

/* Returns network time in milliseconds. The clock stands still during an update so that
   everything in the update shares one timestamp. */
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

/* Sends a message to a channel's machine if the channel has a connection slot. Out-of-band messages travel outside
   the stream and can use the owner's address before the handshake.
   An open stream clears the waiting bit for this message type and queues the message. Sizes are in bytes. */
void network_observer_send_message(s_network_observer *observer, long owner, long channel_index,
	bool out_of_band, long message_type, long message_size, const void *message);

/* Tells the sender whether to defer a message of this type. It waits below 4 KiB of free stream space, or below
   12 KiB for a marked message type. Without an established connection the result is false. This function and
   the next two ignore owner. All owners share the channel's marks. */
bool network_observer_channel_must_wait(
	s_network_observer *observer, long owner, long channel_index, long message_type);

/* Marks this message type for the higher retry threshold if the link is established. */
void network_observer_mark_message(
	s_network_observer *observer, long owner, long channel_index, long message_type);

/* Returns true if the connection is established and either the last reliable send is no longer recent
   or the acknowledgment timer has not expired. A false result lets a peer accept a new host. */
bool network_observer_channel_is_responsive(s_network_observer *observer, long owner, long channel_index);

/* Returns true if the connection has an active simulation callback.
   The machine that runs the authoritative simulation sets the callback's active flag. */
bool __fastcall link_connection_has_active_callback(s_link_connection *connection);

/* Returns true and writes the bandwidth measurements when both rates and at least one completed period exist.
   Otherwise it returns false and writes nothing. The measurements are the peak and smoothed rates in bits
   per second and the fraction of completed periods that were unconstrained.
   An active channel qualifies if it meets its packet rate target and either its budget holds
   no data back or it delivers at least the configured number of bits per second.
   A period is unconstrained when the fraction of qualifying channels exceeds the configured threshold.
   The observer counts a period only when the fraction stays on the same side of that threshold
   for the configured time. */
bool __fastcall network_observer_get_bandwidth(
	s_network_observer *observer, long *peak_bandwidth, real *unconstrained_fraction, long *smoothed_bandwidth);

/* Returns an e_transport_connect_status. An unset address is idle. */
long __fastcall network_observer_channel_connect_status(s_network_observer *observer, long channel_index);

/* Releases connections and outstanding quality probes, then clears the registered owners. */
void __fastcall network_observer_dispose_channels(s_network_observer *observer);

/* Returns true if the remote member is a voice route target when target is set, or if this machine
   has voice waiting to send to that member otherwise. The route test leaves voice_bytes_needed
   untouched. A successful queue test writes the number of bytes needed. */
bool __fastcall network_observer_channel_has_voice(long channel_index, bool target, long *voice_bytes_needed);

/* Returns true when a gap in reliable sends calls for a packet to keep the connection open.
   The connection must have reached the establishing state and at least one owner must accept the channel.
   A live session accepts links to or from its host. The simulation watcher accepts every channel it owns. */
bool __fastcall network_observer_channel_needs_host_keepalive(s_network_observer *observer, long channel_index);

/* Adds the owner to the channel matching the full remote address and returns its index.
   A connected channel immediately tells the owner its sequence number. A new address needs
   a free slot or the first unowned slot and a new connection. Returns NONE if either is unavailable. */
long __fastcall network_observer_attach_channel(
	s_network_observer *observer, long owner_index, const XNADDR *address);

/* Registers the link and message services, clears owners and channels, disables bandwidth control and returns true. */
bool __fastcall network_observer_initialize(
	s_network_observer *observer, void *packet_link, s_network_observer_configuration *configuration,
	void *protocol_registry, void *out_of_band_sender);

/* Resets measurements and starts the shared budget at the estimated rate less a reserve, subject to
   the configured floor. Channels get fresh limits on the next bandwidth update. */
void __fastcall network_observer_reset_bandwidth(s_network_observer *observer);

/* Returns true and writes the quality measurements for an active channel.
   These are the smoothed round-trip delay in milliseconds, the rate limit in packets per second,
   delivery in bits per second and loss as an integer percent.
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

/* Answers another machine's request to connect. It accepts if the address and connection flags are valid and an
   owned channel to the sender exists. A refusal echoes the sequence number of the attempt. */
void __stdcall network_observer_answer_connect_request(
	void *observer_pointer, s_network_address_and_port const *address, void const *message);

/* Asks for a connection on a channel. If the channel has a connection slot, this restarts a closed channel and
   starts the handshake as soon as the address and retry schedule allow. */
void __fastcall network_observer_request_channel(s_network_observer *observer, long channel_index);

/* Runs the observer for one frame, before the link sends the frame's packets: retires unused channels, advances
   open connections and adjusts the limits for game traffic and voice. */
void __fastcall network_observer_update(s_network_observer *observer);

/* Gives each surviving channel a new connection if one is free and resumes its retry schedule. */
void __fastcall network_observer_recreate_connections(s_network_observer *observer);

#endif
