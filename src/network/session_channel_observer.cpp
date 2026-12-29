// @flags /O2 /Ob1 /arch:SSE /Gr
/* The network observer keeps one channel to each remote machine, connects it and decides how much this machine
   may send on it. The three sessions (party, party being joined, match) and the simulation own the channels.
   Owners that talk to the same machine share one.
   Start at network_observer_update, which runs every frame before the connections send their packets.
   This file sets the limits. s_network_observer::build_packet in network_observer_packet_pacing.cpp decides which
   limits apply to each packet. Host keepalives bypass them.

   Connections: network_observer_attach_channel gives an owner a channel. channel_advance_connection looks up the
   address and starts the handshake, and network_observer_answer_connect_request takes one from another machine.
   network_observer_update_connection tells the owners when a connection starts or ends.
   network_observer_channel_update_qos_lookup measures the quality of service (QoS) of a new channel once.

   Shared limits: network_observer_update_channel_budgets divides the shared send budget equally among the
   channels that the simulation uses. A channel with limits of its own uses those instead.

   Limits of a single channel: with bandwidth control on, network_observer_control_bandwidth measures every
   established channel. Such a channel is called active. It has a budget in bits per second, a burst in bytes
   and a rate in packets per second. Reliable packets count toward the burst until the stream processes their
   delivery or loss in send order. Bytes acknowledged ahead of a gap still count toward the burst.
   A trial (probe) raises one or more of the limits to see
   whether delivery improves without too much extra delay. Backoff lowers them for a while after packet loss.
   The packet methods of s_network_observer count the traffic for this.

   Voice: network_observer_set_voice_restriction can make voice go through one machine, the relay, to save upload.

   A callback here is what a simulation view attaches to the connection it uses. It is active on the machine
   that runs the authoritative simulation.

   Time: the file begins with the network clock (network_clock_now, network_clock_elapsed) and the time since a
   session started (network_session_time_since_start). Much other network code reads both. */

#include "base_definitions.h"
#include "globals.h"
#include "session_channel_observer.h"
#include "layout_checks.h"
#include "machine_address.h"
#include "network_session_records.h"
#include "network_configuration_records.h"
#include "real_math_types.h"
#include "network_voice.h"
#include "network_streams.h"
#include "network_message_types.h"
#include "network_connection_messages.h"
#include "party_and_match_sessions.h"
#include "network_session_codecs.h"
#include "session_message_dispatch.h"
#include "out_of_band_packets.h"
#include "link_connection.h"
#include "network_qos.h"
#include "link_endpoints_and_routes.h"
#include "main_frame_timing.h"
#include "string_format.h"
#include "x87_round.h"
#include "array_sort.h"
#include <xtl.h>
#include <string.h>
#include <float.h>

enum
{
	k_send_window_bytes = k_stream_window_size * k_stream_fragment_size,  /* message fragments still in the window */
	k_connection_name_capacity = 256,       /* with the terminator */
	k_round_trip_deviations_per_burst = 2,
	k_newest_packet_lost_flag = 1,
	k_ipv4_octet_mask = 255,
	k_ipv4_second_octet_mask = 0xff00,  /* counted from the low byte */
	k_ipv4_third_octet_mask = 0xff0000,
	k_initial_budget_ceiling = 1024,        /* kilobits per second */
	k_kilobit_shift = 10,
	k_bits_per_kilobit = 1 << k_kilobit_shift,
	k_milliseconds_per_second = 1000,
	k_byte_rate_to_bit_rate = k_stream_bits_per_byte * k_milliseconds_per_second,  /* bytes/ms to bits/s */
	k_video_refresh_rate_50_hz = 50
};

#define k_seconds_per_millisecond 0.001f
#define k_milliseconds_per_second_real 1000.0f
#define k_bits_per_kilobit_real 1024.0f
#define k_bits_per_byte_real 8.0f
#define k_frame_rate_at_50_hz 25.0f
#define k_default_frame_rate 30.0f
#define k_half_frame_rate_scale 0.5f
#define k_packet_rate_epsilon 0.0001f
#define k_unlimited_packet_rate -1.0f

/* The observer's connections use both streams and the connection's own client. */
enum
{
	k_observer_connection_flags = _link_connection_acknowledgement_stream_flag | _link_connection_message_stream_flag |
		_link_connection_own_client_flag
};

// Turns a machine's full address into one to send to, with the session key at key_index (xnet_key_registry.cpp).
bool transport_security_find_address(long key_index, long uses_local_addresses, word port,
	const XNADDR *xnaddr, s_network_address_and_port *address);

// Returns network time in milliseconds. While g_network_time_is_fixed is set, every caller gets the same timestamp.
// The main loop and the loading screens set it while they receive packets, while they run the network services and
// while they update the sessions, this observer and the connections. Otherwise, as between these updates while a
// game loads, the clock follows the system tick count.
// @retail 0x75870
long network_clock_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

// Returns the milliseconds since start_time on the same clock.
// @retail 0x75890
long network_clock_elapsed(long start_time)
{
	long now;
	if (g_network_time_is_fixed)
		now = g_network_time_fixed_value;
	else
		now = GetTickCount();
	return now - start_time;
}

s_network_session_list *g_session_channel_session_list;

/* Returns the milliseconds since a session started, or zero if the session or its clock offset is unavailable.
   This uses the live tick count plus the session's offset, even when network time is fixed. */
// @retail 0x758c0
long network_session_time_since_start(const s_session_id *session_id)
{
	long result = 0;
	s_network_session_list *session_list = g_session_channel_session_list;
	if (session_list)
	{
		c_network_game_session *session = network_session_manager_find_session(session_list, session_id);
		if (session && session->has_clock_offset)
			result = GetTickCount() + session->clock_offset_milliseconds;
	}
	return result;
}

// Tells whether the simulation has an active callback on this connection. The callback is active on the machine
// that runs the authoritative simulation.
// @retail 0x75910
bool link_connection_has_active_callback(s_link_connection *connection)
{
	s_connection_callback *callback = connection->callback;
	return callback && callback->active;
}

// Copies the connection's address and returns true if the slot has an address to give.
// The observer and session message dispatcher call the address lookup out of line to match the original's code.
inline __declspec(noinline) bool link_connection_get_address(s_link_connection *connection, s_network_address_and_port *address);

// Copies the address of a connection and returns true, or returns false for a free or newly allocated slot.
// A closed connection still holds its last address.
// @retail 0x75930
bool link_connection_get_address(s_link_connection *connection, s_network_address_and_port *address)
{
	bool result = false;
	if (connection->state != _link_connection_state_free && connection->state != _link_connection_state_initialized)
	{
		*address = connection->address;
		result = true;
	}
	return result;
}

// Stores the session credentials with which an owner's channels look up addresses. A key index of NONE disables
// them but leaves the stored ID and key in place.
// @retail 0x75a90
void network_observer_set_owner_key(s_network_observer *observer, long owner, long key_index,
	const byte *key, const s_session_id *id, long uses_local_addresses)
{
	if (key_index != NONE)
	{
		observer->owners[owner].key_index = key_index;
		s_network_observer_owner *record = &observer->owners[owner];
		record->uses_local_addresses = uses_local_addresses;
		record->id = *id;
		// key points to the bytes of an XNKEY, as the session stores them.
		record->key = *(const XNKEY *)key;
	}
	else
	{
		observer->owners[owner].key_index = NONE;
	}
}

// Finds the owner's channel that uses a link connection, or returns NONE.
// Here and below, a channel in state zero (_network_observer_channel_state_free) is an unused slot.
// @retail 0x75ce0
long network_observer_find_channel(s_network_observer *observer, long owner, long connection_index)
{
	long result = NONE;

	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		s_network_observer_channel *channel = &observer->channels[i];
		if (channel->state && channel->connection_index == connection_index && (channel->owner_mask & (1 << owner)))
		{
			result = i;
			break;
		}
	}
	return result;
}

// Finds the owner's channel to a machine, or returns NONE. Session members identify a machine by the six
// hardware address bytes in its full address.
// @retail 0x75d30
long network_observer_find_channel_by_machine(s_network_observer *observer, long owner, const s_machine_address *address)
{
	long result = NONE;
	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		if (observer->channels[i].state && (observer->channels[i].owner_mask & (1 << owner)))
		{
			s_network_observer_channel *channel = &observer->channels[i];
			// A member's identity is the same full address, with a name for these six bytes.
			s_machine_address machine = ((const s_session_member_identity *)&channel->remote_address)->machine;
			if (memcmp(address, &machine, sizeof(machine)) == 0)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Closes a channel's connection because a session asks for it. The channel keeps its slot.
// @retail 0x75e40
void network_observer_close_channel(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state > _link_connection_state_closed)
			link_connection_close(connection, _link_connection_close_reason_session_request);
	}
}

/* Looks up a remote machine's address with one owner's session credentials and starts a secure connection to it.
   Returns true if both succeed, and writes the address and the credentials.
   On failure it clears only the address. */
// @retail 0x783d0
bool network_observer_get_owner_address(s_network_observer *observer, long owner, const XNADDR *xnaddr,
	s_network_address_and_port *address, long *key_index, s_session_id *id, XNKEY *key)
{
	bool result = false;
	if (observer->owners[owner].channel_owner && observer->owners[owner].key_index != NONE)
	{
		s_network_address_and_port secure_address;
		if (transport_security_find_address(observer->owners[owner].key_index, observer->owners[owner].uses_local_addresses,
			k_connection_port, xnaddr, &secure_address) && transport_security_connect(&secure_address))
		{
			*address = secure_address;
			*key_index = observer->owners[owner].key_index;
			*id = observer->owners[owner].id;
			*key = observer->owners[owner].key;
			result = true;
		}
	}
	if (!result)
		memset(address, 0, sizeof(*address));
	return result;
}

// Queues a message for the remote machine. With out_of_band set, it goes to the message gateway, which sends it
// outside the connection. Before the channel has an address, the given owner's session credentials can supply it.
// Otherwise the message goes to the message stream of an open connection, and its type loses the mark that
// network_observer_mark_message sets. Both paths need a connection slot. An out-of-band message needs an address.
// A stream message needs an open connection.
// @retail 0x75e80
void network_observer_send_message(s_network_observer *observer, long owner, long channel_index, bool out_of_band,
	long message_type, long message_size, const void *message)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];

	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (out_of_band)
		{
			s_network_address_and_port address;
			if (transport_address_is_set(&channel->address))
			{
				address = channel->address;
			}
			else
			{
				long key_index;
				s_session_id id;
				XNKEY key;
				if (!network_observer_get_owner_address(observer, owner, &channel->remote_address, &address, &key_index, &id, &key))
					return;
			}
			network_message_out_of_band_queue(observer->out_of_band_sender, (long)&address, message_type, message_size, (void *)message);
		}
		else if (connection->state > _link_connection_state_closed)
		{
			unsigned __int64 bit = (unsigned __int64)1 << message_type;
			if (channel->deferred_message_mask & bit)
				channel->deferred_message_mask &= ~bit;
			message_stream_queue_message(network_message_stream_get(connection->message_stream_index), message_type, message_size, message);
		}
	}
}

// Tells the caller whether to defer a message of this type. On an established connection a message waits until a
// quarter of the send window is free. A type that network_observer_mark_message has marked waits until three
// quarters are free. Without an established connection the result is false.
// @retail 0x768b0
bool network_observer_channel_must_wait(s_network_observer *observer, long owner, long channel_index, long message_type)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	bool result = false;

	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state == _link_connection_state_established)
		{
			if (!(channel->deferred_message_mask & ((unsigned __int64)1 << message_type)))
				result = link_connection_send_capacity(connection) * 4 < k_send_window_bytes;
			else
				result = link_connection_send_capacity(connection) * 4 < 3 * k_send_window_bytes;
		}
	}
	return result;
}

// Marks a message type as deferred if the connection is established. network_observer_channel_must_wait then
// asks for more free space. The next attempt to queue that type on the open message stream clears the mark.
// All owners share the mark.
// @retail 0x76930
void network_observer_mark_message(s_network_observer *observer, long owner, long channel_index, long message_type)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];

	if (channel->connection_index != NONE && link_connection_get(channel->connection_index)->state == _link_connection_state_established)
	{
		unsigned __int64 bit = (unsigned __int64)1 << message_type;
		if (!(channel->deferred_message_mask & bit))
			channel->deferred_message_mask |= bit;
	}
}

/* Returns network time in milliseconds, just as network_clock_now does.
   The original writes out the clock read in these callers. */
static inline long observer_time_get(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

// Changes the channel's state and records the time, from which the retry delays run.
// Closing the channel notifies every owner, even though the observer keeps the slot for a retry.
// @retail 0x77330
void network_observer_set_channel_state(s_network_observer *observer, long state, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->state != state)
	{
		channel->state = state;
		channel->state_start_time = observer_time_get();
		if (channel->state == _network_observer_channel_state_closed)
		{
			for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
			{
				if (channel->owner_mask & (1 << i))
					observer->owners[i].channel_owner->channel_closed(channel_index);
			}
		}
	}
}

// Gives the measured upload of this machine: the peak and smoothed rates in bits per second, and the fraction of
// measurement periods in which enough channels reached their targets to call the upload unconstrained.
// network_observer_update_bandwidth counts the periods. Returns false and leaves the outputs untouched until both
// rates and at least one completed period exist.
// @retail 0x75c80
bool network_observer_get_bandwidth(s_network_observer *observer, long *peak_bandwidth,
	real *unconstrained_fraction, long *smoothed_bandwidth)
{
	bool result = false;
	if (observer->peak_bandwidth != NONE && observer->smoothed_bandwidth != NONE)
	{
		long constrained_periods = observer->constrained_period_count;
		if (observer->unconstrained_period_count + constrained_periods > 0)
		{
			real fraction = (real)observer->unconstrained_period_count /
				(real)(observer->unconstrained_period_count + constrained_periods);
			*peak_bandwidth = observer->peak_bandwidth;
			*unconstrained_fraction = fraction;
			*smoothed_bandwidth = observer->smoothed_bandwidth;
			result = true;
		}
	}
	return result;
}

// Tells whether the remote machine still answers. Returns false without an established connection, or if there was
// a recent attempt to send a reliable packet but no acknowledgment for acknowledgement_wait_time.
// After a longer pause in reliable sends the silence means nothing. The handshake restarts both timers.
// A false result lets a peer consider a new host.
// @retail 0x769a0
bool network_observer_channel_is_responsive(s_network_observer *observer, long owner, long channel_index)
{
	// The original reads the observer through the address of its parameter.
	s_network_observer *const *observer_reference = &observer;
	s_network_observer_channel *channel = &(*observer_reference)->channels[channel_index];
	bool result = false;
	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state == _link_connection_state_established)
		{
			long last_reliable_send = connection->timers[_link_connection_timer_reliable_sent].time;
			long since_reliable_send = observer_time_get() - last_reliable_send;
			long last_acknowledgement = 0;
			if (connection->state > _link_connection_state_closed)
				last_acknowledgement = connection->timers[_link_connection_timer_acknowledged].time;
			long now = observer_time_get();
			if (since_reliable_send < observer->configuration->reliable_send_recency_time &&
				now - last_acknowledgement >= observer->configuration->acknowledgement_wait_time)
				result = false;
			else
				result = true;
		}
	}
	return result;
}

/* Closes an established connection after sustained sending and prolonged silence from the peer.
   A break in sending restarts only the wait for sustained sending. */
// @retail 0x773a0
void network_observer_check_channel_activity(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->state)
	{
		if (channel->connection_index != NONE)
		{
			s_link_connection *connection = link_connection_get(channel->connection_index);
			if (connection->state == _link_connection_state_established)
			{
				long last_send = connection->timers[_link_connection_timer_packet_sent].time;
				if (observer_time_get() - last_send < observer->configuration->recent_send_time)
				{
					long sending_time = network_clock_elapsed(channel->activity_start_time);
					long connection_state = connection->state;
					long last_receive_time = 0;
					if (connection_state > _link_connection_state_closed)
						last_receive_time = connection->timers[_link_connection_timer_packet_received].time;
					long since_receive = network_clock_elapsed(last_receive_time);
					if (sending_time >= observer->configuration->sustained_send_time &&
						since_receive >= observer->configuration->receive_silence_time)
						link_connection_close(connection, _link_connection_close_reason_peer_silent);
					return;
				}
			}
		}
		channel->activity_start_time = observer_time_get();
	}
}

// Returns the milliseconds since a time. Like observer_time_get, this keeps the clock read inline in the
// original callers.
static inline long observer_time_since(long time)
{
	return observer_time_get() - time;
}

/* Winds down a channel that has no owners, or whose owners allow no retry, and returns true once the observer can
   give it up. This function closes an established connection for the given reason when its send window is empty.
   The wait ends after unused_channel_wait_time even with messages pending, after blocked_channel_wait_time
   without such messages, or at once if the channel has no address.
   The jumps stand to match the original's code. */
// @retail 0x77580
bool network_observer_channel_wind_down(s_network_observer *observer, long channel_index, long reason)
{
	bool finished = false;
	bool blocked = true;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state == _link_connection_state_established)
		{
			if (link_connection_send_capacity(connection) < k_send_window_bytes)
				blocked = false;
			else
				link_connection_close(connection, reason);
		}
	}
	if (!channel->idle_start_time)
		channel->idle_start_time = observer_time_get();
	bool expired = observer_time_since(channel->idle_start_time) > g_network_configuration.observer.unused_channel_wait_time;
	if (blocked)
	{
		if (!channel->blocked_start_time)
			channel->blocked_start_time = observer_time_get();
		long blocked_time = observer_time_since(channel->blocked_start_time);
		if (expired || blocked_time > g_network_configuration.observer.blocked_channel_wait_time)
		{
			finished = true;
			goto end_wind_down;
		}
	}
	else
	{
		channel->blocked_start_time = 0;
		if (expired)
		{
			finished = true;
			goto end_wind_down;
		}
	}
	if (!transport_address_is_set(&channel->address))
	{
		finished = true;
		goto end_wind_down;
	}
end_wind_down:
	return finished;
}

// Gets the connection status of the channel's address. A channel without an address reports idle,
// even if an out-of-band send started a connection.
// @retail 0x78580
long network_observer_channel_connect_status(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	long result = _transport_connect_status_idle;
	if (transport_address_is_set(&channel->address))
		result = transport_security_get_connect_status(&channel->address);
	return result;
}

// Gets the bandwidth, in bits per second, that a channel needs to send so many packets per second.
// The configured payload depends on whether the simulation uses the connection. The network overhead of every
// packet counts too.
// @retail 0x78150
long network_observer_required_bits_per_second(s_network_observer *observer, bool has_callback, real packets_per_second)
{
	long payload_bytes = has_callback ?
		observer->configuration->callback_payload_bytes : observer->configuration->standard_payload_bytes;
	return real_to_long((real)(payload_bytes * k_stream_bits_per_byte + k_vdp_overhead_bytes * k_stream_bits_per_byte) *
		packets_per_second);
}

/* Drops a channel's address. The observer first closes the connection and flushes pending out-of-band messages.
   For a secure address it also closes the network library's connection behind it.
   Marking the owner excludes it from address searches until the channel clears failed_owner_mask.
   Out-of-band sends can still use that owner. */
// @retail 0x784a0
void network_observer_channel_forget_address(s_network_observer *observer, long channel_index, bool mark_owner, long reason)
{
	// Taking the address keeps the close reason on the stack across the lookup.
	long const *reason_reference = &reason;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state > _link_connection_state_closed)
			link_connection_close(connection, *reason_reference);
	}
	s_network_address_and_port *address = &channel->address;
	if (transport_address_is_set(address))
	{
		network_message_gateway_send_pending_messages_to_address(observer->out_of_band_sender, address);
		if (mark_owner && channel->owner_index >= 0 && channel->owner_index < MAXIMUM_OBSERVER_OWNERS)
			channel->failed_owner_mask |= 1 << channel->owner_index;
		dword ipv4_address;
		if (transport_address_to_secure_xnet_ip(address, &ipv4_address))
			XNetUnregisterInAddr(*(IN_ADDR *)&ipv4_address);
		memset(address, 0, sizeof(*address));
	}
}

// Empties a channel slot for reuse. This releases both the connection and any quality of service lookup in flight.
// @retail 0x76ef0
void network_observer_channel_dispose(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	network_observer_channel_forget_address(observer, channel_index, false, _link_connection_close_reason_channel_unused);
	if (channel->connection_index != NONE)
	{
		link_connection_dispose(link_connection_get(channel->connection_index));
		channel->connection_index = NONE;
	}
	if (channel->qos_handle != NONE)
	{
		qos_release(channel->qos_handle);
		channel->qos_handle = NONE;
	}
	// Clearing the slot also clears the two NONE values, so both are set again below.
	memset(channel, 0, sizeof(*channel));
	channel->connection_index = NONE;
	channel->qos_handle = NONE;
}

// Frees every channel and clears the owners and the pointers to the configuration, the registry of message types
// and the packet link. The observer keeps its pointer to the message gateway.
// @retail 0x75a40
void network_observer_dispose_channels(s_network_observer *observer)
{
	for (long channel_index = 0; channel_index < MAXIMUM_OBSERVER_CHANNELS; channel_index++)
	{
		if (observer->channels[channel_index].state != _network_observer_channel_state_free)
			network_observer_channel_dispose(observer, channel_index);
	}
	memset(observer->owners, 0, sizeof(observer->owners));
	observer->configuration = NULL;
	observer->protocol_registry = NULL;
	observer->packet_link = NULL;
}

/* Moves the channel on when the secure connection to its address has come up, failed or been lost.
   While the channel waits for the address, pending leaves it waiting and connected makes it ready. Any other
   status drops the address and adds an attempt. In every later state, any status but connected drops the address
   and restarts the search with the attempt count at zero. Dropping a set address marks its owner as failed
   if the channel has a valid owner index. */
// @retail 0x76f50
void network_observer_channel_check_connect(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	long state = channel->state;
	if (state == _network_observer_channel_state_free)
		return;
	if (state > _network_observer_channel_state_free)
	{
		if (state <= _network_observer_channel_state_find_address)
			return;
		if (state == _network_observer_channel_state_address_pending)
		{
			long status = network_observer_channel_connect_status(observer, channel_index);
			if (status == _transport_connect_status_connected)
			{
				network_observer_set_channel_state(observer, _network_observer_channel_state_address_ready, channel_index);
			}
			else if (status != _transport_connect_status_pending)
			{
				network_observer_channel_forget_address(observer, channel_index, true, _link_connection_close_reason_none);
				network_observer_set_channel_state(observer, _network_observer_channel_state_find_address, channel_index);
				channel->attempts++;
			}
			return;
		}
	}
	if (network_observer_channel_connect_status(observer, channel_index) != _transport_connect_status_connected)
	{
		network_observer_channel_forget_address(observer, channel_index, true, _link_connection_close_reason_address_lost);
		network_observer_set_channel_state(observer, _network_observer_channel_state_find_address, channel_index);
		channel->attempts = 0;
	}
}

/* Finds an address for the remote machine and returns whether the channel has one.
   It keeps a pending or connected address. Otherwise it tries the channel's owners in order until the
   credentials of one start a connection. Only a registered owner with a session key can supply an address.
   The search skips owners marked in failed_owner_mask. */
// @retail 0x78330
bool network_observer_channel_find_address(s_network_observer *observer, long channel_index)
{
	// The owner search keeps its failure result on the stack to match the original's code.
	volatile bool result = false;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	long status = network_observer_channel_connect_status(observer, channel_index);
	if (status > _transport_connect_status_idle && status <= _transport_connect_status_connected)
		return true;
	network_observer_channel_forget_address(observer, channel_index, false, _link_connection_close_reason_none);
	for (long owner = 0; owner < MAXIMUM_OBSERVER_OWNERS; owner++)
	{
		if ((channel->owner_mask & (1 << owner)) && !(channel->failed_owner_mask & (1 << owner)) &&
			network_observer_get_owner_address(observer, owner, &channel->remote_address,
				&channel->address, &channel->key_index, &channel->id, &channel->key))
		{
			channel->owner_index = owner;
			return true;
		}
	}
	return result;
}

// Finds the channel that uses a link connection, whoever owns it, or returns NONE.
static inline long network_observer_find_channel_by_connection(s_network_observer *observer, long connection_index)
{
	long result = NONE;
	for (long channel_index = 0; channel_index < MAXIMUM_OBSERVER_CHANNELS; channel_index++)
	{
		s_network_observer_channel *channel = &observer->channels[channel_index];
		if (channel->state && channel->connection_index == connection_index)
		{
			result = channel_index;
			break;
		}
	}
	return result;
}

// Does nothing with an incoming packet but look up its channel. Only acknowledgments count toward the delivery rate.
// @retail 0x76640
void s_network_observer::packet_arrived(long connection_index, long size)
{
	// The original discards the result of this lookup.
	long channel_index = network_observer_find_channel_by_connection(this, connection_index);
}

/* Counts every outgoing packet toward the shared send rate. An active channel also counts the bytes for this
   measurement cycle. The clients of a connection write the parts of its packets. If one had to leave data for a
   later packet, the channel takes that as a sign that its budget was too small. */
// @retail 0x76670
void s_network_observer::packet_sent(long connection_index, long size, bool client_deferred_data)
{
	long channel_index = network_observer_find_channel_by_connection(this, connection_index);
	network_statistics_add(&statistics_sent, size);
	if (channels[channel_index].active)
	{
		channels[channel_index].sent_bytes += size;
		if (client_deferred_data)
			channels[channel_index].budget_limited = true;
	}
}

void network_observer_channel_receive_sample(s_network_observer *observer, long index, long bytes, long delay, long stream_delay);

// Counts a packet that the other machine has acknowledged. The size estimates bytes on the wire,
// and the delay measures the round trip in milliseconds. An active channel also takes both as a sample.
// @retail 0x76720
void s_network_observer::packet_acknowledged(long connection_index, long size, long delay)
{
	long channel_index = network_observer_find_channel_by_connection(this, connection_index);
	s_network_observer_channel *channel = &channels[channel_index];
	s_link_connection *connection = link_connection_get(channel->connection_index);
	network_statistics_add(&channel->statistics_received, size);
	if (channel->active)
	{
		long stream_delay = 0;
		// The pool lookup returns the header that both kinds of stream begin with, hence the cast.
		if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_acknowledgement_stream_flag))
			stream_delay = ((c_network_acknowledgement_stream *)
				network_acknowledgement_stream_get(connection->acknowledgement_stream_index))->m_round_trip_average;
		network_observer_channel_receive_sample(this, channel_index, size, delay, stream_delay);
	}
}

void network_observer_channel_record_outcome(s_network_observer *observer, long index, bool delivered);

// Records whether a packet was delivered or lost, and whether late. loss_samples counts the lost packets.
// congestion_samples also counts late replies, and a lost packet counts as late.
// Only loss feeds an active channel's immediate decision to back off.
// @retail 0x76810
void s_network_observer::packet_retired(long connection_index, bool delivered, bool late)
{
	long channel_index = network_observer_find_channel_by_connection(this, connection_index);
	s_network_observer_channel *channel = &channels[channel_index];
	network_samples_add(&channel->loss_samples, !delivered);
	network_samples_add(&channel->congestion_samples, late);
	if (channel->active)
		network_observer_channel_record_outcome(this, channel_index, delivered);
}

// Returns true if voice and its engine are initialized and voice mode is not off.
static inline bool observer_voice_enabled(void)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = g_voice_globals.mode != _voice_mode_off;
	return result;
}

// Tells whether voice waits to be sent to the channel's machine. Only a successful queue test writes the number
// of bytes it needs.
// With test_route set, tells instead whether this machine's voice goes to that machine directly. A relay, which passes
// voice on for others, counts every machine. voice_bytes_needed then stays untouched.
// Voice follows either the party or the match. The result is false if the machine is no member of that session.
// @retail 0x76520
bool network_observer_channel_has_voice(long channel_index, bool test_route, long *voice_bytes_needed)
{
	bool result = false;
	c_network_game_session *session = NULL;
	bool found = false;
	if (observer_voice_enabled())
	{
		switch (g_voice_globals.session_kind)
		{
		case _network_session_kind_party:
			found = network_session_manager_get_party(&session);
			break;
		case _network_session_kind_match:
			found = network_session_manager_get_match(&session);
			break;
		}
	}
	if (found)
	{
		long member = session->find_member_by_channel(channel_index);
		if (member != NONE)
		{
			if (test_route)
				result = voice_member_is_route_target(member);
			else if (voice_member_has_channel(member))
			{
				result = true;
				*voice_bytes_needed = voice_member_get_packet_size(member);
			}
		}
	}
	return result;
}

// Tells whether an idle connection needs a reliable packet to keep it open. That is so once the peer's handshake has
// arrived, the timer for reliable sends has run for host_send_idle_time and an owner accepts the channel.
// The handshake and every attempt to send a reliable packet restart the timer. A live session accepts connections
// to or from its host. The simulation accepts every channel it owns.
// @retail 0x77940
bool network_observer_channel_needs_host_keepalive(s_network_observer *observer, long channel_index)
{
	bool result = false;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state >= _link_connection_state_establishing)
		{
			long last_reliable_send = 0;
			if (connection->state > _link_connection_state_closed)
				last_reliable_send = connection->timers[_link_connection_timer_reliable_sent].time;
			if (observer_time_get() - last_reliable_send >= observer->configuration->host_send_idle_time)
			{
				for (long owner = 0; owner < MAXIMUM_OBSERVER_OWNERS; owner++)
				{
					if ((channel->owner_mask & (1 << owner)) && observer->owners[owner].channel_owner->accepts_channel(channel_index))
					{
						result = true;
						goto finish_host_check;
					}
				}
			}
			goto finish_host_check;
		}
	}
finish_host_check:
	return result;
}

// The connection and budget updates address channel fields by byte offset to match the original's code.
#define CHANNEL_MEMBER(type, channel, field) (*(type *)((byte *)(channel) + offsetof(s_network_observer_channel, field)))

static inline void observer_statistics_reset(s_network_statistics *statistics);

// Updates the channel from the state of its connection and tells the owners when a connection starts or ends.
// Starting a connection gives it a new local sequence number. A changed number ends the old connection for the
// owners even when the new one is already up.
// @retail 0x76ff0
void network_observer_update_connection(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->state)
	{
		s_link_connection *connection = NULL;
		if (channel->connection_index != NONE)
		{
			connection = link_connection_get(channel->connection_index);

			// Choose the channel's next state from what became of the handshake or the connection.
			// The empty cases and __assume(0) list every state, so the switch needs no range check.
			switch (channel->state)
			{
			case _network_observer_channel_state_closed:
				break;
			case _network_observer_channel_state_find_address:
				break;
			case _network_observer_channel_state_address_pending:
				break;
			case _network_observer_channel_state_address_ready:
				break;
			case _network_observer_channel_state_connect_wait:
				break;
			case _network_observer_channel_state_connecting:
			case _network_observer_channel_state_reconnecting:
				if (connection->state == _link_connection_state_established)
					network_observer_set_channel_state(observer, _network_observer_channel_state_established, channel_index);
				else if (connection->state <= _link_connection_state_closed)
				{
					switch (connection->close_reason)
					{
					case _link_connection_close_reason_host_unreachable:
						// With the state changed here, the test for connecting below fails. The channel ends up in
						// reconnect_wait with one attempt. If a retry is allowed, the next address check restarts
						// the search.
						network_observer_channel_forget_address(observer, channel_index, true, _link_connection_close_reason_none);
						network_observer_set_channel_state(observer, _network_observer_channel_state_find_address, channel_index);
						channel->attempts = 0;
						break;
					case _link_connection_close_reason_link_closed:
					case _link_connection_close_reason_no_route:
					case _link_connection_close_reason_refused:
						network_observer_channel_forget_address(observer, channel_index, true, _link_connection_close_reason_attempt_failed);
						network_observer_set_channel_state(observer, _network_observer_channel_state_closed, channel_index);
						goto state_updated;
					}
					if (channel->state == _network_observer_channel_state_connecting)
					{
						network_observer_set_channel_state(observer, _network_observer_channel_state_connect_wait, channel_index);
						channel->attempts++;
					}
					else
					{
						network_observer_set_channel_state(observer, _network_observer_channel_state_reconnect_wait, channel_index);
						channel->attempts++;
					}
				}
				break;
			case _network_observer_channel_state_established:
				if (connection->state != _link_connection_state_established)
				{
					if (connection->state > _link_connection_state_closed)
						network_observer_set_channel_state(observer, _network_observer_channel_state_reconnecting, channel_index);
					else
					{
						network_observer_set_channel_state(observer, _network_observer_channel_state_reconnect_wait, channel_index);
						channel->attempts = 0;
					}
				}
				break;
			case _network_observer_channel_state_reconnect_wait:
				break;
			default:
				__assume(0);
			}
		}
		else
		{
			// A channel without a connection slot can only close.
			network_observer_channel_forget_address(observer, channel_index, true, _link_connection_close_reason_none);
			network_observer_set_channel_state(observer, _network_observer_channel_state_closed, channel_index);
		}

	state_updated:
		// Tell the owners that the connection they know of has ended.
		if (channel->flags & _network_observer_channel_connected_flag)
		{
			if (!connection || connection->state != _link_connection_state_established ||
				connection->local_sequence != channel->local_sequence)
			{
				for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
					if (channel->owner_mask & (1 << i))
						observer->owners[i].channel_owner->channel_connection_changed(channel_index, channel->local_sequence, false);
				channel->flags &= ~_network_observer_channel_connected_flag;
				channel->local_sequence = NONE;
			}
		}

		// Start a new connection with empty traffic windows, no loss or congestion samples and no shared limits.
		// The measurements of bandwidth control, with loss_window among them, stay.
		if (!(channel->flags & _network_observer_channel_connected_flag) && channel->state == _network_observer_channel_state_established)
		{
			channel->activity_start_time = observer_time_get();
			observer_statistics_reset(&channel->statistics_sent);
			observer_statistics_reset(&channel->statistics_received);
			network_samples_reset(&channel->loss_samples);
			network_samples_reset(&channel->congestion_samples);
			CHANNEL_MEMBER(long, channel, shared_budget) = NONE;
			CHANNEL_MEMBER(long, channel, shared_burst) = NONE;
			CHANNEL_MEMBER(real, channel, shared_rate) = k_unlimited_packet_rate;

			// Backdate the two send clocks by one second so the first packet can go out.
			CHANNEL_MEMBER(long, channel, send_clock_time) = observer_time_get() - k_milliseconds_per_second;
			long refresh = g_video_refresh_rate;
			if (refresh <= 0)
				refresh = k_default_video_refresh_rate;
			// This is the frame clock: the screen refresh on which the last frame was due to end, not the
			// display's live count. The cast reads the counter's 64-bit value member. Taking the address of
			// the count matches the original's code here and in the other functions that read it.
			CHANNEL_MEMBER(__int64, channel, send_clock_vblank_count) =
				*(__int64 *)&g_main_time_last_frame_target_vblank - refresh;

			// Tell the owners. The kept sequence tells a replacement connection from this one.
			channel->flags |= _network_observer_channel_connected_flag | _network_observer_channel_was_connected_flag;
			channel->local_sequence = connection->local_sequence;
			for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
				if (channel->owner_mask & (1 << i))
					observer->owners[i].channel_owner->channel_connection_changed(channel_index, channel->local_sequence, true);
		}
	}
}

// Sets the length of a traffic window in milliseconds and empties it.
static inline void observer_statistics_initialize(s_network_statistics *statistics, long interval)
{
	statistics->interval = interval;
	statistics->period = statistics->interval / NUMBER_OF_STATISTICS_SAMPLES;
	statistics->rate_scale = k_milliseconds_per_second_real / statistics->interval;
	observer_statistics_reset(statistics);
}

/* Writes a machine's address as the name of its connection and returns the string. The connection pool ignores
   the name. New channels append the hardware address to the dotted IP address. Recreated connections use just
   the IP address. The byte swap matches the original's code. */
static __forceinline char *format_connection_name(const XNADDR *address, char *string, long capacity, bool include_hardware)
{
	XNADDR remote = *address;
	byte const *hardware = remote.abEnet;
	// The address arrives in network byte order. The middle octets move one byte each.
	dword ip = remote.ina.s_addr;
	ip = (((ip & k_ipv4_third_octet_mask) | (ip >> 16)) >> 8) |
		(((ip << 16) | (ip & k_ipv4_second_octet_mask)) << 8);
	string_format_bounded(string, capacity, "%hd.%hd.%hd.%hd", ip >> 24,
		(ip >> 16) & k_ipv4_octet_mask, (ip >> 8) & k_ipv4_octet_mask, ip & k_ipv4_octet_mask);
	if (include_hardware)
		string_append_formatted(string, capacity, "!MAC=%02X:%02X:%02X:%02X:%02X:%02X",
			hardware[0], hardware[1], hardware[2], hardware[3], hardware[4], hardware[5]);
	return string;
}

// Adds an owner to the channel for a remote machine and returns the channel's index.
// Owners share a channel when the full remote address matches. A new address gets
// a free slot or, if all slots are in use, the first channel without an owner.
// Returns NONE if there is no such slot, or if the pool has no connection for it.
// An owner leaves a channel by clearing its bit in owner_mask.
// @retail 0x76aa0
long network_observer_attach_channel(s_network_observer *observer, long owner_index, const XNADDR *address)
{
	long i = 0;
	s_network_observer_channel *channel_list = observer->channels;
	long result = NONE;

	// Look for an existing channel before reserving a slot.
	for (; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		if (channel_list[i].state && !memcmp(address, &channel_list[i].remote_address, sizeof(*address)))
		{
			result = i;
			break;
		}
	}

	// Prefer a free slot so an unused connection can finish sending.
	if (result == NONE)
	{
		long index = NONE;
		for (long j = 0; j < MAXIMUM_OBSERVER_CHANNELS; j++)
		{
			if (!channel_list[j].state)
			{
				index = j;
				break;
			}
		}

		// With no free slots, release the first channel without an owner, as network_observer_channel_dispose does.
		if (index == NONE)
		{
			for (long j = 0; j < MAXIMUM_OBSERVER_CHANNELS; j++)
			{
				if (channel_list[j].state && !channel_list[j].owner_mask)
				{
					index = j;
					s_network_observer_channel *channel = &observer->channels[j];
					network_observer_channel_forget_address(observer, j, false, _link_connection_close_reason_channel_unused);
					if (channel->connection_index != NONE)
					{
						link_connection_dispose(link_connection_get(channel->connection_index));
						channel->connection_index = NONE;
					}
					if (channel->qos_handle != NONE)
					{
						qos_release(channel->qos_handle);
						channel->qos_handle = NONE;
					}
					memset(channel, 0, sizeof(*channel));
					channel->connection_index = NONE;
					channel->qos_handle = NONE;
					break;
				}
			}
		}

		// Allocate the connection before committing the slot to this address.
		if (index != NONE)
		{
			// The second pointer to the observer stands to match the original's code, here and at the end.
			s_network_observer *same_observer = observer;
			s_network_observer_channel *channel = &same_observer->channels[index];
			char name[k_connection_name_capacity];
			format_connection_name(address, name, sizeof(name), true);
			long connection_index = link_connection_allocate((long)name, k_observer_connection_flags);
			if (connection_index != NONE)
			{
				channel->connection_index = connection_index;
				link_connection_get(connection_index)->owner = same_observer;
				channel->state = _network_observer_channel_state_find_address;
				channel->state_start_time = observer_time_get();
				channel->local_sequence = NONE;
				memcpy(&channel->remote_address, address, sizeof(*address));
				channel->activity_start_time = observer_time_get();
				channel->idle_start_time = 0;
				channel->blocked_start_time = 0;

				// Start fresh traffic and packet outcome windows.
				observer_statistics_initialize(&channel->statistics_sent, same_observer->configuration->traffic_window_time);
				observer_statistics_initialize(&channel->statistics_received, same_observer->configuration->traffic_window_time);
				channel->loss_samples.count = same_observer->configuration->outcome_sample_count;
				network_samples_reset(&channel->loss_samples);
				channel->congestion_samples.count = same_observer->configuration->outcome_sample_count;
				network_samples_reset(&channel->congestion_samples);
				channel->attempts = 0;
				channel->failed_owner_mask = 0;
				channel->owner_index = NONE;
				network_observer_channel_forget_address(same_observer, index, false, _link_connection_close_reason_none);
				result = index;
			}
		}
	}

	// A connected channel reports its sequence even to an existing owner.
	if (result != NONE)
	{
		s_network_observer *same_observer = observer;
		s_network_observer_channel *channel = &same_observer->channels[result];
		channel->owner_mask |= (byte)(1 << owner_index);
		if (channel->flags & _network_observer_channel_connected_flag)
			same_observer->owners[owner_index].channel_owner->channel_connection_changed(result, channel->local_sequence, true);
	}
	return result;
}

// Returns the nominal frame rate for scheduling packets, 25 frames per second at 50 Hz and 30 otherwise.
// A slow frame does not change it.
static inline real network_frame_rate(void)
{
	long refresh = g_video_refresh_rate;
	if (refresh <= 0)
		refresh = k_default_video_refresh_rate;
	return refresh == k_video_refresh_rate_50_hz ? k_frame_rate_at_50_hz : k_default_frame_rate;
}

/* Returns the fastest configured rate in packets per second that the budget in bits per second covers.
   If it covers none, the last and slowest rate comes back all the same. The optional cap allows at most one packet
   every two frames. The rates are fractions of the frame rate, from fastest to slowest. */
// @retail 0x78090
real network_observer_packet_rate_for_budget(s_network_observer *observer, long budget, bool has_callback, bool cap_at_half_rate)
{
	real frame_rate = network_frame_rate();
	long payload_bytes = has_callback ?
		observer->configuration->callback_payload_bytes : observer->configuration->standard_payload_bytes;
	real affordable_rate = (real)budget /
		(real)(payload_bytes * k_stream_bits_per_byte + k_vdp_overhead_bytes * k_stream_bits_per_byte);
	long rate_count = observer->configuration->packet_rate_count;
	real result = 0.0f;
	for (long i = 0; i < rate_count - 1; i++)
	{
		real rate = observer->configuration->rates[i] * frame_rate;
		if (affordable_rate >= rate)
		{
			result = rate;
			break;
		}
	}
	if (result == 0.0f)
		result = observer->configuration->rates[rate_count - 1] * frame_rate;
	if (cap_at_half_rate)
	{
		real maximum = frame_rate * k_half_frame_rate_scale;
		if (result > maximum)
			result = maximum;
	}
	return result;
}

/* Returns true if the packet rate plus k_packet_rate_epsilon is below any selected target.
   The targets are the configured fraction of the frame rate and the full or half frame rate. */
PRIVATE __forceinline bool packet_rate_is_below_limits(real frame_rate, real rate, s_network_observer *observer,
	bool check_configured, bool check_frame_rate, bool use_half_rate)
{
	bool below_limit = false;
	if (check_configured && rate + k_packet_rate_epsilon < observer->configuration->target_frame_fraction * frame_rate)
		below_limit = true;
	if (check_frame_rate)
	{
		if (use_half_rate)
			frame_rate *= k_half_frame_rate_scale;
		if (rate + k_packet_rate_epsilon < frame_rate)
			below_limit = true;
	}
	return below_limit;
}

// Returns true if the packet rate plus k_packet_rate_epsilon is below any selected target.
// use_half_rate halves only the frame rate target, leaving the configured fraction unchanged.
// @retail 0x78190
bool network_observer_rate_below(s_network_observer *observer, real rate, bool check_configured,
	bool check_frame_rate, bool use_half_rate)
{
	real frame_rate = network_frame_rate();
	return packet_rate_is_below_limits(frame_rate, rate, observer, check_configured, check_frame_rate, use_half_rate);
}

/* Returns the next configured packet rate above the minimum, or the minimum if none is higher.
   The optional cap of one packet every two frames can put the result below the minimum. */
// @retail 0x78210
real network_observer_rate_above(s_network_observer *observer, real minimum, bool cap_at_half_rate)
{
	real frame_rate = network_frame_rate();
	real result = FLT_MAX;
	s_network_observer_configuration *configuration = observer->configuration;
	for (long i = configuration->packet_rate_count - 1; i >= 0; i--)
	{
		real rate = frame_rate * configuration->rates[i];
		if (rate > minimum && result > rate)
			result = rate;
	}
	if (result == FLT_MAX)
		result = minimum;
	if (cap_at_half_rate)
	{
		real maximum = frame_rate * k_half_frame_rate_scale;
		if (result > maximum)
			result = maximum;
	}
	return result;
}

// Initializes the observer and always returns true. It keeps the pointers to the packet link, the settings, the
// registry of message types and the message gateway, clears all owners and channel slots, empties the count of
// sent traffic and leaves bandwidth control disabled. network_observer_reset_bandwidth sets the bandwidth
// measurements and the shared budget.
// @retail 0x75970
bool network_observer_initialize(s_network_observer *observer, void *packet_link,
	s_network_observer_configuration *configuration, void *protocol_registry,
	s_network_message_gateway *out_of_band_sender)
{
	observer->packet_link = packet_link;
	observer->protocol_registry = protocol_registry;
	observer->out_of_band_sender = out_of_band_sender;
	observer->configuration = configuration;
	memset(observer->owners, 0, sizeof(observer->owners));
	network_statistics_initialize(&observer->statistics_sent, observer->configuration->traffic_window_time);
	observer->cycle_reset_pending = true;
	observer->undo_probes_pending = false;
	observer->should_sample_sent_rate = false;
	observer->cycle_start_time = NONE;
	observer->probe_update_time = observer_time_get();
	observer->busiest_reduction_time = observer_time_get();
	for (long channel_index = 0; channel_index < MAXIMUM_OBSERVER_CHANNELS; channel_index++)
	{
		s_network_observer_channel *channel = &observer->channels[channel_index];
		memset(channel, 0, sizeof(*channel));
		channel->connection_index = NONE;
		channel->qos_handle = NONE;
	}
	observer->bandwidth_control_enabled = false;
	return true;
}

// Takes one measurement of the upload. A total delivery above the peak becomes the new peak, and one above the
// smoothed rate can raise that rate if the smoothed increment is large enough. Only a sample of the send rate
// can start or lower the smoothed rate
// (network_observer_update_bandwidth_cycle).
// A channel qualifies if its packet rate meets its targets and its budget either held nothing back or still let
// qualifying_receive_rate through. While the share of qualifying channels stays above qualifying_channel_fraction
// for measurement_hold_time, that counts as one unconstrained period. At or below the fraction it counts as a
// constrained one. Without active channels the period's timer runs on.
// @retail 0x77f90
void network_observer_update_bandwidth(s_network_observer *observer, long delivery_rate,
	long active_channel_count, long qualifying_channel_count)
{
	if (active_channel_count > 0)
	{
		bool unconstrained;
		if ((real)qualifying_channel_count > (real)active_channel_count * observer->configuration->qualifying_channel_fraction)
			unconstrained = true;
		else
			unconstrained = false;
		if (observer->period_start_time == NONE || observer->is_unconstrained != unconstrained)
		{
			observer->is_unconstrained = unconstrained;
			observer->period_start_time = observer_time_get();
		}
		if (observer_time_since(observer->period_start_time) >= observer->configuration->measurement_hold_time)
		{
			observer->period_counts[observer->is_unconstrained]++;
			observer->period_start_time = observer_time_get();
		}
	}
	if (delivery_rate > observer->peak_bandwidth)
		observer->peak_bandwidth = delivery_rate;
	if (observer->smoothed_bandwidth != NONE && delivery_rate > observer->smoothed_bandwidth)
		observer->smoothed_bandwidth +=
			(delivery_rate - observer->smoothed_bandwidth) >> observer->configuration->bandwidth_smoothing_shift;
}

// Empties a traffic window but keeps its length.
static inline void observer_statistics_reset(s_network_statistics *statistics)
{
	statistics->packets = 0;
	statistics->bytes = 0;
	statistics->period_start = 0;
	memset(&statistics->current, 0, sizeof(statistics->current));
	statistics->sample_index = 0;
	memset(statistics->samples, 0, sizeof(statistics->samples));
	memset(&statistics->total, 0, sizeof(statistics->total));
}

/* Resets bandwidth measurements and stops measuring active channels.
   The shared budget starts at the estimate less a reserve, subject to the configured floor.
   Its units are 1,024 bits per second. Bandwidth control keeps its current setting. If it is on,
   network_observer_control_bandwidth starts measuring the established channels again. */
// @retail 0x75af0
void network_observer_reset_bandwidth(s_network_observer *observer)
{
	observer->budget_floor = observer->configuration->minimum_shared_budget;
	observer->budget_ceiling = k_initial_budget_ceiling;
	observer->is_unconstrained = false;
	observer->peak_bandwidth = NONE;
	observer->smoothed_bandwidth = NONE;
	observer->period_start_time = NONE;
	memset(observer->period_counts, 0, sizeof(observer->period_counts));
	observer_statistics_reset(&observer->statistics_sent);
	observer->total_budget = observer->estimated_bandwidth / k_bits_per_kilobit - observer->configuration->initial_budget_reserve;
	observer->total_budget = observer->total_budget > observer->budget_floor ? observer->total_budget : observer->budget_floor;
	observer->budget_update_time = observer_time_get();
	observer->budget_reduction_time = observer_time_get();
	observer->clear_tick_count = 0;
	observer->congested_tick_count = 0;
	observer->is_rate_limited = false;
	observer->budget_channel_count = 0;
	observer->channel_budget = 0;
	observer->active_channel_rate = 0.0f;
	observer->inactive_channel_rate = 0.0f;
	observer->probe_update_time = NONE;
	observer->busiest_reduction_time = NONE;
	observer->cycle_start_time = NONE;
	observer->cycle_reset_pending = true;
	observer->bandwidth_reset_time = observer_time_get();
	s_network_observer_channel *channel = &observer->channels[0];
	long channels_left = MAXIMUM_OBSERVER_CHANNELS;
	do
	{
		if (channel->state && channel->active)
			channel->active = false;
		channel++;
	} while (--channels_left);
}

/* Measures the quality of service (QoS) to the remote machine once, with the first owner that has a session key.
   If the lookup cannot start, the next update tries again. Once it completes, the channel counts as measured,
   even without a usable result, and no other lookup follows. The channel keeps the measurements, whose median round
   trip network_session_get_member_latency reads. The pointer and size of the reply data are cleared, since the
   data belongs to the lookup. */
// @retail 0x77480
void network_observer_channel_update_qos_lookup(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->state && channel->qos_handle == NONE && !(channel->flags & _network_observer_channel_qos_done_flag))
	{
		for (long owner = 0; owner < MAXIMUM_OBSERVER_OWNERS; owner++)
		{
			if ((channel->owner_mask & (1 << owner)) && observer->owners[owner].key_index != NONE)
			{
				s_qos_target target;
				// The lookup uses the console's type (XNKID) for the same session ID.
				*(s_session_id *)&target.session_id = observer->owners[owner].id;
				target.key = observer->owners[owner].key;
				target.address = channel->remote_address;
				// One target, at the default rate for this kind of lookup.
				channel->qos_handle = qos_lookup(_qos_lookup_eight_probes, 1, NONE, &target);
				break;
			}
		}
	}
	long handle = channel->qos_handle;
	if (handle != NONE && qos_is_complete(handle))
	{
		s_qos_result *result = &channel->qos_result;
		// Taking the address of the QoS result pointer keeps it on the stack to match the original's code.
		s_qos_result *const *result_reference = &result;
		if (qos_target_result(handle, 0, *result_reference))
		{
			channel->flags |= _network_observer_channel_qos_valid_flag;
			channel->qos_result.data = NULL;
			channel->qos_result.data_size = 0;
		}
		qos_release(channel->qos_handle);
		channel->qos_handle = NONE;
		channel->flags |= _network_observer_channel_qos_done_flag;
	}
}

/* The bandwidth code needs a separate view of s_network_observer_channel to keep the
   original order of address calculations. The fields have the same names and meanings. Some functions
   below read one channel through both types. Only the count and total of loss_samples are used here. */
struct s_observer_bandwidth_channel
{
	long state;
	byte state_fields[offsetof(s_network_observer_channel, connection_index) - sizeof(long)];
	long connection_index;
	byte connection_fields[offsetof(s_network_observer_channel, loss_samples) -
		offsetof(s_network_observer_channel, connection_index) - sizeof(long)];
	s_network_samples loss_samples;
	byte sample_and_share_fields[offsetof(s_network_observer_channel, active) -
		offsetof(s_network_observer_channel, loss_samples) - sizeof(s_network_samples)];
	bool active;
	bool wanted;
	bool has_callback;
	bool callback_active;
	bool callback_inactive;
	byte padding_before_budget[3];
	long budget;
	long burst;
	real rate;
	bool rate_limited;
	bool budget_limited;
	bool burst_limited;
	byte padding_before_sent_bytes;
	long sent_bytes;
	long received_bytes;
	long stream_delay;
	long smoothed_delay;
	long smoothed_interval;
	long loss_count;
	dword loss_window;
	bool backoff;
	byte padding_before_backoff_time[3];
	long backoff_time;
	long backoff_delay;
	long backoff_budget;
	long backoff_burst;
	real backoff_rate;
	long loss_penalty;
	long probe_state;
	long probe_reset_time;
	long sample_time;
	long probe_time;
	long probe_failures;
	long baseline_delay;
	bool probe_pending;
	byte padding_before_saved_budget[3];
	long saved_budget;
	long saved_burst;
	real saved_rate;
	long probe_delay;
	long probe_received_rate;
	bool probe_budget_limited;
	bool probe_rate_limited;
	bool probe_burst_limited;
	byte padding_before_measured_sent_rate;
	long measured_sent_rate;
	long measured_received_rate;
	long constrained_cycles;
	long unconstrained_cycles;
};
CHECK_LAYOUT(offsetof(s_observer_bandwidth_channel, loss_samples.count) == offsetof(s_network_observer_channel, loss_samples.count));
CHECK_LAYOUT(offsetof(s_observer_bandwidth_channel, loss_samples.total) == offsetof(s_network_observer_channel, loss_samples.total));
CHECK_LAYOUT(offsetof(s_observer_bandwidth_channel, active) == offsetof(s_network_observer_channel, active));
CHECK_LAYOUT(offsetof(s_observer_bandwidth_channel, probe_state) == offsetof(s_network_observer_channel, probe_state));
CHECK_LAYOUT(sizeof(s_observer_bandwidth_channel) == offsetof(s_network_observer_channel, deferred_message_mask));

// Returns the bits per second that another channel must exceed to share this channel's cut: the higher of this
// channel's delivery and send rates, as last measured, plus the configured margin.
static __forceinline long observer_channel_rate_plus_margin(s_observer_bandwidth_channel *channel,
	s_network_observer_configuration *configuration)
{
	long sent_rate = channel->measured_sent_rate;
	long higher_rate = channel->measured_received_rate;
	higher_rate = higher_rate > sent_rate ? higher_rate : sent_rate;
	long margin = configuration->busiest_channel_margin;
	return margin + higher_rate;
}

// Cuts the budget of the busiest active channel, which shares the cut that the caller makes on this one.
// The busiest is the channel with the highest rate, delivery or sending. Nothing happens if its rate is not
// higher than this channel's by more than the configured margin, or if the last such cut is too recent.
// A channel with a simulation callback cannot pay for one without. If the busiest is spared for that,
// no other takes its place.
// @retail 0x79a10
void network_observer_reduce_busiest_channel(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long elapsed = NONE;
	long last_reduction = observer->busiest_reduction_time;
	if (last_reduction != NONE)
		elapsed = observer_time_get() - last_reduction;
	if (elapsed == NONE || elapsed >= observer->configuration->shared_reduction_wait_time)
	{
		bool has_callback = channel->has_callback;
		long selected = NONE;
		long maximum = observer_channel_rate_plus_margin(channel, observer->configuration);
		bool selected_has_callback = has_callback;
		for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
		{
			s_observer_bandwidth_channel *candidate = (s_observer_bandwidth_channel *)&observer->channels[i];
			if (candidate->state && candidate->active)
			{
				long rate = candidate->measured_received_rate > candidate->measured_sent_rate ?
					candidate->measured_received_rate : candidate->measured_sent_rate;
				if (rate > maximum)
				{
					selected_has_callback = candidate->has_callback;
					selected = i;
					maximum = rate;
				}
			}
		}
		if (selected != NONE && (!selected_has_callback || has_callback))
		{
			observer->channel_reduce_bandwidth(selected, false);
			observer->busiest_reduction_time = observer_time_get();
		}
	}
}

void network_observer_channel_set_rate(s_network_observer *observer, long index, long budget, long burst, real rate);
void network_observer_channel_reset_probe(s_network_observer *observer, long index);
void network_observer_channel_undo_probe(s_network_observer *observer, long index);

// Rounds to a whole number using the current x87 rounding mode.
// This helper around real_to_long stands to match the original's code.
static __forceinline long observer_round(real value)
{
	return real_to_long(value);
}

// Lowers a channel's send limits for a while after packet loss. This state is called backoff. The configured minimums
// can prevent a reduction. The limits of the moment, even those of a trial or an earlier backoff, are saved first.
// They come back with an acknowledgment after a wait (network_observer_channel_receive_sample).
// Each backoff also adds to loss_penalty. At its threshold the saved limits are cut too.
// @retail 0x79850
void network_observer_channel_back_off(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	channel->backoff = true;
	channel->backoff_budget = channel->budget;
	channel->backoff_burst = channel->burst;
	channel->backoff_rate = channel->rate;
	channel->backoff_delay = channel->smoothed_delay;
	channel->backoff_time = observer_time_get();
	channel->probe_reset_time = channel->backoff_time;
	if (channel->probe_state == _network_observer_probe_trial || channel->probe_state == _network_observer_probe_succeeded)
		network_observer_channel_undo_probe(observer, index);
	long budget = observer_round(channel->budget * observer->configuration->backoff_budget_scale);
	long burst = observer_round(channel->burst * observer->configuration->backoff_budget_scale);
	long minimum_budget = observer->configuration->minimum_channel_budget;
	long minimum_burst = observer->configuration->minimum_burst_bytes;
	if (budget <= minimum_budget)
		budget = minimum_budget;
	if (burst <= minimum_burst)
		burst = minimum_burst;
	real rate = network_observer_packet_rate_for_budget(observer, budget, channel->has_callback, channel->callback_inactive);
	long delay = channel->baseline_delay;

	// Cap the burst at the bytes that the budget covers in one baseline round trip, plus the share of one more packet.
	// intervals counts the packets of that round trip, with one at its start.
	long intervals = real_truncate(delay * rate * k_seconds_per_millisecond) + 1;
	long burst_intervals = intervals + 1;
	long bytes_per_interval = delay * budget / (intervals * k_byte_rate_to_bit_rate);

	// The reference keeps the division separate from the burst calculation.
	long const &interval_bytes = bytes_per_interval;
	long limited_burst = burst_intervals * interval_bytes;
	long burst_floor = observer->configuration->minimum_burst_bytes;
	long limit = limited_burst > burst_floor ? limited_burst : burst_floor;
	if (burst > limit)
		burst = limit;
	network_observer_channel_set_rate(observer, index, budget, burst, rate);
	channel->loss_penalty += observer->configuration->loss_penalty_increment;
	if (channel->loss_penalty >= observer->configuration->loss_penalty_threshold)
	{
		observer->channel_reduce_bandwidth(index, false);
		channel->loss_penalty = 0;
	}
}

// Records whether a packet was delivered and backs off when a lost packet brings the losses in the window to the
// configured fraction. The fraction is of the full window, even while fewer packets have been recorded.
// loss_window has one bit per packet, the newest lowest, and a set bit means loss. Backoff clears it and the count.
// @retail 0x797b0
void network_observer_channel_record_outcome(s_network_observer *observer, long index, bool delivered)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	dword oldest_packet_flag = 1 << (observer->configuration->loss_window_count - 1);
	if (channel->loss_window & oldest_packet_flag)
		channel->loss_count--;
	channel->loss_window = (channel->loss_window & ~oldest_packet_flag) << 1;
	if (!delivered)
	{
		channel->loss_window |= k_newest_packet_lost_flag;
		channel->loss_count++;
		if ((real)channel->loss_count >=
			(real)observer->configuration->loss_window_count * observer->configuration->backoff_loss_fraction)
		{
			network_observer_channel_back_off(observer, index);
			channel->loss_count = 0;
			channel->loss_window = 0;
		}
	}
}

// Starts measuring a channel, which makes it active, and assigns its budget, burst and packet rate.
// If the initial budget would take the active channels over their combined limit, the new channel gets an equal
// share instead and the others are scaled to take up the rest, which can also raise them. The configured minimums
// can still put the total over the limit.
// @retail 0x78e60
void network_observer_channel_start_bandwidth(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long allocated_budget = 0;
	long active_channels = 0;
	s_link_connection *connection = link_connection_get(channel->connection_index);

	// Add up the bandwidth already assigned to other channels.
	for (short i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		s_observer_bandwidth_channel *other = (s_observer_bandwidth_channel *)&observer->channels[i];
		if (other->state && other->active)
		{
			active_channels++;
			allocated_budget += other->budget;
		}
	}

	// All channels together may use three quarters of a reliable estimate or half of any other, each up to a cap
	// of its own. With no estimate, the observer treats the maximum bandwidth as reliable.
	long budget = observer->configuration->initial_channel_budget;
	long requested = budget + allocated_budget;
	long limit;
	// Both budget caps are read by byte offset to match the original's code.
	if (observer->estimate_is_reliable[0])
	{
		long available = observer->estimated_bandwidth * 3 / 4;
		long cap = *(long *)((byte *)observer->configuration +
			offsetof(s_network_observer_configuration, measured_budget_cap));
		limit = available > cap ? cap : available;
	}
	else
	{
		long available = observer->estimated_bandwidth / 2;
		long cap = *(long *)((byte *)observer->configuration +
			offsetof(s_network_observer_configuration, unmeasured_budget_cap));
		limit = available > cap ? cap : available;
	}

	// For a while after the measurements are reset, the combined limit covers at least one startup allowance per channel.
	long reset_time = observer->bandwidth_reset_time;
	if (observer_time_get() - reset_time <= observer->configuration->startup_window_time)
	{
		long startup_floor = (active_channels + 1) * observer->configuration->startup_channel_floor;
		if (limit <= startup_floor)
			limit = startup_floor;
	}

	// Share out the limit, or what the other channels already hold if that is more. The new channel gets an equal
	// share. One factor for all scales the other budgets and bursts, down or up, to take the rest.
	if (requested > limit)
	{
		long pool = allocated_budget > limit ? allocated_budget : limit;
		budget = pool / (active_channels + 1);
		long floor = observer->configuration->minimum_channel_budget;
		if (budget <= floor)
			budget = floor;
		if (active_channels > 0 && (real)allocated_budget > 0.0f)
		{
			real scale = (real)(pool - budget) / (real)allocated_budget;
			for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
			{
				s_observer_bandwidth_channel *other = (s_observer_bandwidth_channel *)&observer->channels[i];
				if (other->state && other->active)
				{
					long scaled_budget = observer_round(other->budget * scale);
					long burst = observer_round(other->burst * scale);
					long minimum = observer->configuration->minimum_channel_budget;
					long minimum_burst = observer->configuration->minimum_burst_bytes;
					if (scaled_budget <= minimum)
						scaled_budget = minimum;
					if (burst <= minimum_burst)
						burst = minimum_burst;
					// The original takes the callback flags of the new channel here, not those of the channel
					// whose rate it sets. The reset below has not renewed them yet.
					real rate = network_observer_packet_rate_for_budget(observer, scaled_budget,
						channel->has_callback, channel->callback_inactive);
					network_observer_channel_set_rate(observer, i, scaled_budget, burst, rate);
				}
			}
		}
	}

	// Clear all fields of bandwidth control, from active up to the marks for deferred message types.
	memset(&channel->active, 0, offsetof(s_network_observer_channel, deferred_message_mask) - offsetof(s_network_observer_channel, active));
	channel->active = true;
	channel->wanted = false;
	channel->has_callback = connection->callback != NULL;
	channel->callback_active = connection->callback && connection->callback->active;
	channel->callback_inactive = connection->callback && !connection->callback->active;
	channel->probe_reset_time = NONE;
	channel->sample_time = NONE;
	channel->probe_time = NONE;
	channel->probe_state = _network_observer_probe_idle;

	// Seed the delay estimate from the stream, then apply the configured minimum.
	long delay = 0;
	if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_acknowledgement_stream_flag))
		delay = ((c_network_acknowledgement_stream *)
			network_acknowledgement_stream_get(connection->acknowledgement_stream_index))->m_round_trip_average;
	channel->baseline_delay = delay;
	long minimum_delay = observer->configuration->initial_delay_floor_time;
	if (delay > minimum_delay)
		minimum_delay = delay;
	// The baseline delay is written twice, even when the floor has no effect, to match the original's code.
	channel->baseline_delay = minimum_delay;
	channel->probe_failures = 0;
	channel->smoothed_delay = minimum_delay;
	channel->smoothed_interval = 0;
	real rate = network_observer_packet_rate_for_budget(observer, budget, channel->has_callback, channel->callback_inactive);

	// The burst covers one round trip and the share of one more packet, as in network_observer_channel_back_off.
	long intervals = real_truncate(minimum_delay * rate * k_seconds_per_millisecond) + 1;
	long bytes_per_interval = minimum_delay * budget / (intervals * k_byte_rate_to_bit_rate);
	// The reference and separate burst limit match the original's code.
	long const &interval_bytes = bytes_per_interval;
	long burst = (intervals + 1) * interval_bytes;
	long minimum_burst = observer->configuration->minimum_burst_bytes;
	long clamped_burst = burst > minimum_burst ? burst : minimum_burst;
	real frame_rate = network_frame_rate();
	bool limited = packet_rate_is_below_limits(frame_rate, rate, observer,
		channel->wanted, channel->has_callback, channel->callback_inactive);
	channel->budget = budget;
	channel->rate = rate;
	channel->rate_limited = limited;
	channel->burst = clamped_burst;
}

// Rounds to a whole number as real_to_long does, for the one cut below. The adjacent input and output fields for
// the two x87 instructions match the original's code.
PRIVATE __forceinline long real_to_nearest_long(real value)
{
	struct s_rounded_real
	{
		real input;
		long rounded;
	};
	s_rounded_real conversion;
	conversion.input = value;
	__asm
	{
		fld conversion.input
		fistp conversion.rounded
	}
	return conversion.rounded;
}

// Undoes the channel's trial and cuts its budget by a fraction, up to a maximum and never below the minimum budget.
// The burst shrinks in proportion, down to its own minimum, and the packet rate is chosen again for the new budget.
// During backoff the cut applies to the limits saved for recovery, and the current ones are capped at the result.
// With pass_on set, the busiest channel may also take a cut. The next cycle update undoes the other channels' trials.
// @retail 0x79c00
void s_network_observer::channel_reduce_bandwidth(long channel_index, bool pass_on)
{
	s_network_observer *observer = this;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[channel_index];
	if (pass_on)
		network_observer_reduce_busiest_channel(observer, channel_index);
	if (channel->probe_pending)
		network_observer_channel_undo_probe(observer, channel_index);
	channel->probe_failures = 0;

	// During backoff, base the cut on the limits that would return after recovery.
	long old_budget, old_burst;
	if (channel->backoff)
	{
		old_budget = channel->backoff_budget;
		old_burst = channel->backoff_burst;
	}
	else
	{
		old_budget = channel->budget;
		old_burst = channel->burst;
	}

	// Work out the cut and keep the ratio of burst to budget where the minimums allow it.
	long reduction = real_to_nearest_long(old_budget * observer->configuration->channel_reduction_fraction);
	long cap = observer->configuration->maximum_channel_reduction;
	if (reduction > cap)
		reduction = cap;
	long remaining = old_budget - reduction;
	long minimum_budget = observer->configuration->minimum_channel_budget;
	long budget = remaining > minimum_budget ? remaining : minimum_budget;
	long burst = budget * old_burst / old_budget;
	long floor = observer->configuration->minimum_burst_bytes;
	if (burst <= floor)
		burst = floor;
	real rate = network_observer_packet_rate_for_budget(observer, budget, channel->has_callback, channel->callback_inactive);
	if (channel->backoff)
	{
		// Apply the tighter limits immediately and save the reduced limits for recovery.
		long limited_budget = budget;
		if (channel->budget <= limited_budget)
			limited_budget = channel->budget;
		long limited_burst = channel->burst > burst ? burst : channel->burst;
		real limited_rate = channel->rate > rate ? rate : channel->rate;
		// The original drops the fraction of this rate, but not that of the saved one.
		network_observer_channel_set_rate(observer, channel_index, limited_budget, limited_burst,
			(real)(long)limited_rate);
		channel->backoff_budget = budget;
		channel->backoff_burst = burst;
		channel->backoff_rate = rate;
	}
	else
		network_observer_channel_set_rate(observer, channel_index, budget, burst, rate);

	// Other probes can no longer compare their results against the old traffic mix.
	observer->cycle_reset_pending = true;
	observer->undo_probes_pending = true;
	if (pass_on)
		observer->should_sample_sent_rate = true;
	network_observer_channel_reset_probe(observer, channel_index);
}

// Counts a failure of a channel whose delay is too high before or during a trial. Every reduction_failure_count failures
// cut the budget, which also resets the count. If the count reaches baseline_failure_count first, that failure and
// each one after it raises the baseline delay instead.
// @retail 0x7a160
void network_observer_channel_probe_failed(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	channel->probe_failures++;
	if (channel->probe_failures >= observer->configuration->baseline_failure_count)
		channel->baseline_delay += observer->configuration->baseline_delay_step_time;
	else if (channel->probe_failures % observer->configuration->reduction_failure_count == 0)
		observer->channel_reduce_bandwidth(index, false);
}

long network_observer_channel_get_received_rate(s_network_observer *observer, long index);

/* What comes of the trial of a higher limit. */
enum e_probe_result
{
	_probe_result_success,          /* the delivery rate rose at an acceptable delay */
	_probe_result_undo,
	_probe_result_reduce            /* the increase in delay calls for a budget cut */
};

// Judges a trial of higher limits and returns the e_probe_result for the caller to carry out.
// A measurement cycle that is still too young means undo. A round trip that has grown too much since the trial
// began means a cut. Success needs a higher delivery rate than before the trial and a delay that is acceptable: the round
// trip less the interval between acknowledgments may not exceed the baseline by more than the tolerance.
// Anything else means undo. If the delay was the reason, it also counts as a failure, which can cut the budget
// before this function returns.
// @retail 0x7a1c0
long network_observer_channel_judge_probe(s_network_observer *observer, long index)
{
	long result;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (elapsed >= observer->configuration->probe_readiness_time)
	{
		long received = network_observer_channel_get_received_rate(observer, index);
		long tolerance;
		if (!observer->channels[index].has_callback)
			tolerance = observer->configuration->default_probe_tolerance_time;
		else
			tolerance = observer->configuration->callback_probe_tolerance_time;
		bool acceptable = observer->channels[index].smoothed_delay - observer->channels[index].smoothed_interval <=
			observer->channels[index].baseline_delay + tolerance;
		if (observer->channels[index].smoothed_delay > channel->probe_delay + tolerance)
			result = _probe_result_reduce;
		else if (received > channel->probe_received_rate && acceptable)
			result = _probe_result_success;
		else
		{
			result = _probe_result_undo;
			if (!acceptable)
				network_observer_channel_probe_failed(observer, index);
		}
	}
	else
		result = _probe_result_undo;
	return result;
}

// Returns the bits per second that the other machine has acknowledged in this cycle.
// @retail 0x79560
long network_observer_channel_get_received_rate(s_network_observer *observer, long index)
{
	long result = 0;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (elapsed > 0)
		result = channel->received_bytes * k_byte_rate_to_bit_rate / elapsed;
	return result;
}

// Returns the bits per second sent in this cycle, from estimated packet sizes and including unacknowledged
// packets.
// @retail 0x795b0
long network_observer_channel_get_sent_rate(s_network_observer *observer, long index)
{
	long result = 0;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (elapsed > 0)
		result = channel->sent_bytes * k_byte_rate_to_bit_rate / elapsed;
	return result;
}

// Tries to start a trial of a higher send limit and returns true if it does. It raises the first
// limit that holds traffic back and can rise, checking burst, budget and packet rate in order.
// No trial starts while the measurement cycle is too young or the round has no trial left, or if none of the
// limits that can rise holds traffic back. Only when none of the three can rise does exhausted_out receive true.
// @retail 0x79de0
bool network_observer_channel_start_probe(s_network_observer *observer, long index, bool *exhausted_out)
{
	long higher_budget = 0;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	bool exhausted = false;
	bool changed = false;

	// Work out the next higher value of each limit. A burst grows by the average size of a packet at the present
	// budget and rate. A faster packet rate can still take the budget beyond the step and the cap used here.
	long increase = observer_round(channel->budget * observer->configuration->probe_growth_fraction);
	long maximum_step = observer->configuration->maximum_probe_increment;
	long step = increase <= maximum_step ? increase : maximum_step;
	long cap = observer->configuration->maximum_probe_budget;
	higher_budget = channel->budget + step;
	if (higher_budget > cap)
		higher_budget = cap;
	bool can_raise_budget = higher_budget > channel->budget;
	real bytes_per_packet;
	if (channel->rate > 0.0f)
		bytes_per_packet = (real)channel->budget / (channel->rate * k_bits_per_byte_real);
	else
		bytes_per_packet = 0.0f;
	long higher_burst = channel->burst + (long)bytes_per_packet;
	bool can_raise_burst = higher_burst > channel->burst;
	real higher_rate = network_observer_rate_above(observer, channel->rate, channel->callback_inactive);
	bool can_raise_rate = higher_rate - channel->rate > k_packet_rate_epsilon;
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;

	// Distinguish exhausted limits from a trial waiting for time or a free slot.
	if (!can_raise_budget && !can_raise_burst && !can_raise_rate)
		exhausted = true;
	else if (elapsed >= observer->configuration->probe_readiness_time)
	{
		if (observer->probe_count >= observer->probe_limit)
		{
			// At the probe limit both rates may be sampled and discarded.
			if (observer->configuration->reads_rates_at_limit)
			{
				network_observer_channel_get_sent_rate(observer, index);
				network_observer_channel_get_received_rate(observer, index);
			}
		}
		else
		{
			real rate = channel->rate;
			long budget = channel->budget;
			long burst = channel->burst;

			// Raise the first limit that holds traffic back and can increase. The burst and budget flags are
			// from this cycle. The rate flag stands since the limits were last set.
			if (can_raise_burst && channel->burst_limited)
			{
				burst = higher_burst;
				changed = true;
			}
			else if (can_raise_budget && channel->budget_limited)
			{
				budget = higher_budget;
				changed = true;
			}
			else if (can_raise_rate && channel->rate_limited)
			{
				rate = higher_rate;
				changed = true;
			}

			// A faster rate needs enough budget, and a larger budget needs a matching burst.
			if (rate > channel->rate)
			{
				real required = (real)network_observer_required_bits_per_second(observer, channel->has_callback, rate);
				real current = (real)budget;
				budget = (long)(current > required ? current : required);
			}
			if (budget > channel->budget)
			{
				long scaled = channel->burst * budget / channel->budget;
				if (burst <= scaled)
					burst = scaled;
			}

			// Save the limits, delay and delivery rate for the next probe round.
			if (changed)
			{
				// Sample both rates and keep only the delivery rate for comparison.
				network_observer_channel_get_sent_rate(observer, index);
				long received = network_observer_channel_get_received_rate(observer, index);
				channel->probe_pending = true;
				channel->saved_budget = channel->budget;
				channel->saved_burst = channel->burst;
				channel->saved_rate = channel->rate;
				channel->probe_delay = channel->smoothed_delay;
				channel->probe_received_rate = received;
				channel->probe_budget_limited = false;
				channel->probe_rate_limited = false;
				channel->probe_burst_limited = false;
				network_observer_channel_set_rate(observer, index, budget, burst, rate);
				channel->probe_state = _network_observer_probe_trial;
				long probes_started = observer->probe_count;
				observer->cycle_reset_pending = true;
				observer->probe_count = probes_started + 1;
			}
			channel->probe_time = observer_time_get();
		}
	}
	*exhausted_out = exhausted;
	return changed;
}

// Takes the channel out of its trials and starts the wait before the next one, unless it is already idle.
// The present limits stay. Limits saved by a trial can still be restored while probe_pending is set.
// @retail 0x79d90
void network_observer_channel_reset_probe(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	if (channel->probe_state != _network_observer_probe_idle)
	{
		channel->probe_state = _network_observer_probe_idle;
		channel->probe_reset_time = observer_time_get();
	}
}

// Gives the measurements of an active channel and returns true: the smoothed round trip in milliseconds, the rate
// limit in packets per second, the last saved delivery rate in bits per second, zero before the first, and the
// lost packets as a percentage of the full sample window, even before that many packets have been counted.
// For any other channel it returns false and leaves the outputs untouched.
// @retail 0x78a10
bool network_observer_channel_get_quality(long channel_index, s_network_observer *observer, long *delay, real *rate,
	long *received_rate, long *loss_percent)
{
	bool result = false;
	if (channel_index >= 0 && channel_index < MAXIMUM_OBSERVER_CHANNELS)
	{
		s_observer_bandwidth_channel *channel =
			(s_observer_bandwidth_channel *)&observer->channels[channel_index];
		if (channel->state && channel->active)
		{
			*delay = channel->smoothed_delay;
			*rate = channel->rate;
			*received_rate = channel->measured_received_rate;
			*loss_percent = (long)((real)channel->loss_samples.total / (real)channel->loss_samples.count * 100.0f);
			result = true;
		}
	}
	return result;
}

// Sets the budget in bits per second, the burst in bytes and the rate in packets per second.
// It also notes in rate_limited whether the rate is below a target, which can call for a trial later. A wanted
// channel should reach the configured fraction of the frame rate. One that the simulation uses should reach
// the full frame rate, or half of it if the callback is inactive.
// @retail 0x79600
void network_observer_channel_set_rate(s_network_observer *observer, long index, long budget, long burst, real rate)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	bool limited = network_observer_rate_below(observer, rate, channel->wanted, channel->has_callback, channel->callback_inactive);
	channel->budget = budget;
	channel->rate = rate;
	channel->rate_limited = limited;
	channel->burst = burst;
}

// Returns a ready channel's priority for the next trial, or zero in any other state. It is a bonus for waiting
// less a penalty for the budget, and can be negative. The bonus starts at its maximum. After each
// opportunity it grows again from zero up to that maximum, at a rate that defaults to zero.
// @retail 0x7a2a0
real network_observer_channel_get_probe_priority(s_network_observer *observer, long index)
{
	real result = 0.0f;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	if (channel->probe_state == _network_observer_probe_ready)
	{
		if (channel->probe_time != NONE)
		{
			long last_probe = channel->probe_time;
			result = (real)((observer_time_get() - last_probe) * observer->configuration->probe_priority_gain);
			if (result > observer->configuration->maximum_probe_priority)
				result = observer->configuration->maximum_probe_priority;
		}
		else
			result = observer->configuration->maximum_probe_priority;
		result -= (real)channel->budget * observer->configuration->probe_budget_penalty;
	}
	return result;
}

// Undoes a trial: restores the three limits from before it and makes the channel ready for another.
// Does nothing unless probe_pending says that saved limits are there to restore.
// @retail 0x7a110
void network_observer_channel_undo_probe(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	if (channel->probe_pending)
	{
		network_observer_channel_set_rate(observer, index, channel->saved_budget, channel->saved_burst, channel->saved_rate);
		channel->probe_pending = false;
		channel->probe_state = _network_observer_probe_ready;
	}
}

// Moves a channel one step through its trials, once per probe round. A cycle counts as constrained if a cycle
// with a positive send rate has recorded a limit since the last trial began. Enough constrained cycles in a row
// and enough time since
// the last reset make an idle channel ready. A running trial is judged. A ready channel, or one whose last trial has
// succeeded, can start another. If the latest completed cycle is unconstrained when the round runs, probing
// stops without judging a trial or restoring the old limits.
// @retail 0x7a330
void network_observer_channel_update_probe(s_network_observer *observer, long index)
{
	if (observer->channels[index].probe_state == _network_observer_probe_idle)
	{
		// A channel that has never been reset skips the wait.
		long elapsed = 0;
		long last_reset = observer->channels[index].probe_reset_time;
		if (last_reset != NONE)
			elapsed = observer_time_get() - last_reset;
		if (observer->channels[index].probe_reset_time == NONE || elapsed >= observer->configuration->probe_reset_wait_time)
		{
			if (observer->channels[index].constrained_cycles >= observer->configuration->constrained_cycle_count)
			{
				observer->channels[index].probe_state = _network_observer_probe_ready;
				observer->cycle_reset_pending = true;
			}
		}
	}
	else if (observer->channels[index].unconstrained_cycles > 0)
		network_observer_channel_reset_probe(observer, index);
	else if (observer->channels[index].probe_state == _network_observer_probe_trial)
	{
		// An undo for too much delay can already have cut this channel's budget.
		switch (network_observer_channel_judge_probe(observer, index))
		{
		case _probe_result_success:
			observer->channels[index].probe_state = _network_observer_probe_succeeded;
			break;
		case _probe_result_undo:
			network_observer_channel_undo_probe(observer, index);
			break;
		default: // _probe_result_reduce
			observer->channel_reduce_bandwidth(index, true);
			break;
		}
	}
	else
	{
		long tolerance;
		if (!observer->channels[index].has_callback)
			tolerance = observer->configuration->default_probe_tolerance_time;
		else
			tolerance = observer->configuration->callback_probe_tolerance_time;
		// Try another increase once backoff and the loss penalty are over. Too much delay counts as a failure even
		// before a trial starts.
		bool exhausted = false;
		if (!observer->channels[index].backoff && observer->channels[index].loss_penalty <= 0)
		{
			if (observer->channels[index].smoothed_delay - observer->channels[index].smoothed_interval >
				observer->channels[index].baseline_delay + tolerance)
				network_observer_channel_probe_failed(observer, index);
			else if (!network_observer_channel_start_probe(observer, index, &exhausted) && exhausted)
				network_observer_channel_reset_probe(observer, index);
		}
	}
}

// Ends the measurement cycle of all active channels and restarts their byte counts. A channel that sent anything notes
// which limits held it back. These notes persist until the next trial, so even idle cycles then count as
// constrained. A smoothed round trip below the baseline replaces it and clears the failure count.
// @retail 0x79480
void network_observer_finish_bandwidth_cycle(s_network_observer *observer)
{
	// The original reads the observer through the address of its parameter.
	s_network_observer *const *observer_reference = &observer;
	long now = observer_time_get();
	// The original reads the clock twice and keeps the first reading.
	observer_time_get();
	for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
	{
		s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&(*observer_reference)->channels[index];
		if (channel->state && channel->active)
		{
			long sent_rate = network_observer_channel_get_sent_rate(*observer_reference, index);
			// The original samples both rates but only uses the send rate here.
			network_observer_channel_get_received_rate(*observer_reference, index);
			long delay = channel->smoothed_delay;

			// Only a channel that sent traffic can add a constraint to this probe.
			if (sent_rate > 0)
			{
				channel->probe_budget_limited |= channel->budget_limited;
				channel->probe_rate_limited |= channel->rate_limited;
				channel->probe_burst_limited |= channel->burst_limited;
			}
			if (channel->probe_budget_limited || channel->probe_rate_limited || channel->probe_burst_limited)
			{
				channel->constrained_cycles++;
				channel->unconstrained_cycles = 0;
			}
			else
			{
				channel->unconstrained_cycles++;
				channel->constrained_cycles = 0;
			}

			// The baseline follows the smoothed round trip down. Only failures raise it.
			if (delay < channel->baseline_delay)
			{
				channel->baseline_delay = delay;
				channel->probe_failures = 0;
			}

			// Clear what belongs to the cycle. rate_limited stays as the limits were last set.
			channel->received_bytes = 0;
			channel->sent_bytes = 0;
			channel->budget_limited = false;
			channel->burst_limited = false;
		}
	}
	observer->cycle_start_time = now;
}

// Takes the sample of one acknowledged packet: counts its bytes and smooths the round trip and the interval between
// acknowledgments. The first acknowledgment after the recovery wait ends backoff and restores the saved limits,
// which budget cuts can have lowered. The wait is a multiple of the smoothed round trip now or when backoff
// began, whichever is longer. Only acknowledgments outside backoff reduce the loss penalty.
// @retail 0x79660
void network_observer_channel_receive_sample(s_network_observer *observer, long index, long bytes, long delay, long stream_delay)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long interval = 0;
	channel->received_bytes += bytes;
	channel->stream_delay = stream_delay;
	long last_sample = channel->sample_time;
	if (last_sample != NONE)
		interval = observer_time_get() - last_sample;
	channel->sample_time = observer_time_get();
	channel->smoothed_delay += (delay - channel->smoothed_delay) >> observer->configuration->delay_smoothing_shift;
	channel->smoothed_interval += (interval - channel->smoothed_interval) >> observer->configuration->delay_smoothing_shift;
	if (channel->backoff)
	{
		long recovery_delay = channel->smoothed_delay > channel->backoff_delay ? channel->smoothed_delay : channel->backoff_delay;
		long started = channel->backoff_time;
		if (observer_time_get() - started >= observer->configuration->backoff_delay_multiplier * recovery_delay)
		{
			network_observer_channel_set_rate(observer, index, channel->backoff_budget, channel->backoff_burst, channel->backoff_rate);
			channel->backoff = false;
		}
	}
	else if (channel->loss_penalty > 0)
		channel->loss_penalty--;
}

// Ends the measurement cycle when its time is up or something has asked for a new one. After a budget cut it first
// undoes the trials of all channels and measures no delivery. Otherwise, if the cycle was long enough, it saves the
// rates of each active channel. Their total counts toward the bandwidth estimates only if no channel has a loss penalty.
// After a cut with pass_on set, the total send rate also goes into the smoothed estimate.
// @retail 0x79260
void network_observer_update_bandwidth_cycle(s_network_observer *observer)
{
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (observer->cycle_reset_pending || elapsed >= observer->configuration->bandwidth_cycle_time)
	{
		// A budget cut spoils the comparison for the trials of the other channels, also for those that succeeded.
		if (observer->undo_probes_pending)
		{
			for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
			{
				s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
				if (channel->state && channel->active &&
					(channel->probe_state == _network_observer_probe_trial || channel->probe_state == _network_observer_probe_succeeded))
					network_observer_channel_undo_probe(observer, index);
			}
		}
		else if (elapsed >= observer->configuration->rate_measurement_time)
		{
			// Save each channel's rates, even if a loss penalty rules out the total. network_observer_update_bandwidth
			// says what the qualifying channels are for.
			long penalized_channels = 0;
			long active_channels = 0;
			long qualifying_channels = 0;
			long delivery_rate = 0;
			for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
			{
				s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
				if (channel->state && channel->active)
				{
					long sent = network_observer_channel_get_sent_rate(observer, index);
					long received = network_observer_channel_get_received_rate(observer, index);
					bool meets_budget_test = !channel->budget_limited || received >= observer->configuration->qualifying_receive_rate;
					active_channels++;
					penalized_channels += channel->loss_penalty > 0;
					if (meets_budget_test && !channel->rate_limited)
						qualifying_channels++;
					channel->measured_sent_rate = sent;
					channel->measured_received_rate = received;
					delivery_rate += received;
				}
			}
			if (penalized_channels == 0)
				network_observer_update_bandwidth(observer, delivery_rate, active_channels, qualifying_channels);
		}

		// After a cut with pass_on set, the total send rate starts the smoothed estimate or draws it up or down.
		if (observer->should_sample_sent_rate)
		{
			long sample_count = 0;
			long total_sent_rate = 0;
			for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
			{
				s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
				if (channel->state && channel->active)
				{
					sample_count++;
					long rate = 0;
					// This sample computes the send rate inline to match the original's code.
					long start = observer->cycle_start_time;
					long age = observer_time_get() - start;
					if (age > 0)
						rate = channel->sent_bytes * k_byte_rate_to_bit_rate / age;
					total_sent_rate += rate;
				}
			}
			if (sample_count > 0)
			{
				if (observer->smoothed_bandwidth != NONE)
					observer->smoothed_bandwidth = observer->smoothed_bandwidth +
						((total_sent_rate - observer->smoothed_bandwidth) >> observer->configuration->bandwidth_smoothing_shift);
				else
					observer->smoothed_bandwidth = total_sent_rate;
			}
		}

		// Carry the constraints into the next cycle and restart the byte counts.
		network_observer_finish_bandwidth_cycle(observer);
	}
	observer->cycle_reset_pending = false;
	observer->undo_probes_pending = false;
	observer->should_sample_sent_rate = false;
}

// Sets how many machines can receive this machine's voice directly, once for play and once for the lobby.
// Each limit is the largest number of recipients that the estimated bandwidth supports, or zero.
// Nothing is set unless voice is initialized.
// @retail 0x7a740
void network_observer_set_voice_capacities(s_network_observer *observer)
{
	long game_limit = 0;
	long lobby_limit = 0;
	bool found_lobby_limit = false;
	bool found_game_limit = false;
	// The original reads the observer through the address of its parameter.
	s_network_observer *const *observer_reference = &observer;
	for (long index = MAXIMUM_PLAYERS_PER_SESSION; index > 0; index--)
	{
		if (!found_game_limit && (*observer_reference)->estimated_bandwidth >=
			g_network_configuration.voice_bandwidth_thresholds[_voice_bandwidth_active].values[index])
		{
			game_limit = index;
			found_game_limit = true;
		}
		if (!found_lobby_limit && (*observer_reference)->estimated_bandwidth >=
			g_network_configuration.voice_bandwidth_thresholds[_voice_bandwidth_passive].values[index])
		{
			lobby_limit = index;
			found_lobby_limit = true;
		}
	}
	if (g_voice_globals.initialized)
	{
		g_voice_globals.active_recipient_limit = game_limit;
		g_voice_globals.passive_recipient_limit = lobby_limit;
	}
}

// Decides whether voice has to go through a relay, one machine that passes it on to the others, to save upload.
// Only channels under bandwidth control count. An active simulation callback requires a reachable remote relay
// for all voice if one is available. During backoff it also limits direct delivery to one machine without such
// a relay. Otherwise the configuration must allow the restriction. Backoff on any channel, or a budget or burst
// that held back a channel the simulation uses, then requires a reachable remote relay if one is available.
// Nothing is set unless voice is initialized.
// @retail 0x7a4a0
void network_observer_set_voice_restriction(s_network_observer *observer)
{
	bool backoff = false;
	bool active_callback = false;
	bool limited_callback = false;
	long restriction = _voice_routing_unrestricted;
	for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
	{
		s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
		if (channel->state && channel->active)
		{
			backoff |= channel->backoff;
			active_callback |= channel->has_callback && channel->callback_active;
			limited_callback |= channel->has_callback && (channel->probe_budget_limited || channel->probe_burst_limited);
		}
	}
	if (active_callback)
		restriction = (long)_voice_routing_by_relay + (backoff != false); // one step stricter during backoff
	else if (g_network_configuration.can_restrict_voice_routing && (backoff || limited_callback))
		restriction = _voice_routing_by_relay;
	if (g_voice_globals.initialized)
		g_voice_globals.routing_restriction = restriction;
}

// Returns true if the first channel has lower probe priority and goes after the second.
// The highest priority gets the first chance to probe.
// @retail 0x78a90
bool __stdcall probe_priority_compare(long first, long second, const void *context)
{
	const real *priorities = (const real *)context;
	return priorities[first] < priorities[second];
}

/* Returns true and writes the party session if the manager is initialized and the party has
   a nonzero state. Otherwise it returns false and leaves the output untouched.
   This helper and observer_match_get repeat the lookups in network_session_manager_get_party
   and network_session_manager_get_match as the original has them in network_observer_control_bandwidth. */
static inline bool observer_party_get(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *party = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (party->state)
		{
			*session = party;
			result = true;
		}
	}
	return result;
}

// Returns true and writes the match session if the manager is initialized and the session has a nonzero
// state. Otherwise it returns false and leaves the output untouched.
static inline bool observer_match_get(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *match = (c_network_game_session *)g_session_lifecycle_state.match_session;
		if (match->state)
		{
			*session = match;
			result = true;
		}
	}
	return result;
}

// Measures the established channels while bandwidth control is on, and runs trials of higher send limits on them.
// Each frame it starts or stops measuring channels and ends a trial that raises the delay too much, for as long as
// its saved limits can be restored. Every probe_round_time it also runs a probe round, which judges trials
// and starts new ones in priority order. Measurement cycles can end between rounds.
// @retail 0x78ac0
void network_observer_control_bandwidth(s_network_observer *observer)
{
	byte enabled = observer->bandwidth_control_enabled;
	// Stop measuring a channel that is no longer established, or if bandwidth control is off. Restart it when the
	// simulation's callback appears, disappears or changes activity. base and channel are the same record.
	// Each pass walks from channel to channel by the address of the field it tests, to match the original's code.
	long i = 0;
	byte *flag_cursor = (byte *)observer->channels + offsetof(s_network_observer_channel, active);
	for (; i < MAXIMUM_OBSERVER_CHANNELS; i++, flag_cursor += sizeof(s_network_observer_channel))
	{
		s_network_observer_channel *base = (s_network_observer_channel *)(flag_cursor - offsetof(s_network_observer_channel, active));
		s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)base;
		if (channel->state)
		{
			s_link_connection *connection = link_connection_get(base->connection_index);
			// Both sides of each callback test are cast to bool to match the original's code.
			if (channel->active && (!enabled || connection->state != _link_connection_state_established ||
				(bool)(connection->callback != NULL) != (bool)channel->has_callback ||
				(bool)(connection->callback && connection->callback->active ? 1 : 0) != (bool)channel->callback_active))
			{
				channel->active = false;
				observer->cycle_reset_pending = true;
			}
			if (connection->state == _link_connection_state_established && enabled && !channel->active)
			{
				network_observer_channel_start_bandwidth(observer, i);
				observer->cycle_reset_pending = true;
			}
			if (channel->active)
			{
				/* Trusted channels and voice targets have a target packet rate and can use padding during a probe. */
				bool wanted = false;
				for (long owner = 0; owner < MAXIMUM_OBSERVER_OWNERS; owner++)
				{
					if ((base->owner_mask & (1 << owner)) && observer->owners[owner].channel_owner->channel_is_trusted(i))
					{
						wanted = true;
						break;
					}
				}
				c_network_game_session *session = NULL;
				bool found = false;
				if (observer_voice_enabled())
				{
					switch (g_voice_globals.session_kind)
					{
					case _network_session_kind_party:
						found = observer_party_get(&session);
						break;
					case _network_session_kind_match:
						found = observer_match_get(&session);
						break;
					}
				}
				if (found)
				{
					long member = session->find_member_by_channel(i);
					if (member != NONE && voice_member_is_route_target(member))
						wanted = true;
				}
				if (wanted != channel->wanted)
					channel->wanted = wanted;
			}
		}
	}

	// Excess delay can undo a successful trial and cut both this channel's budget and the busiest channel's.
	i = 0;
	flag_cursor = (byte *)observer->channels + offsetof(s_network_observer_channel, probe_pending);
	for (; i < MAXIMUM_OBSERVER_CHANNELS; i++, flag_cursor += sizeof(s_network_observer_channel))
	{
		s_observer_bandwidth_channel *channel =
			(s_observer_bandwidth_channel *)(flag_cursor - offsetof(s_network_observer_channel, probe_pending));
		if (channel->state && channel->active && channel->probe_pending)
		{
			long tolerance;
			if (!channel->has_callback)
				tolerance = observer->configuration->default_probe_tolerance_time;
			else
				tolerance = observer->configuration->callback_reduction_tolerance_time;
			if (channel->smoothed_delay - channel->smoothed_interval > channel->probe_delay + tolerance)
				observer->channel_reduce_bandwidth(i, true);
		}
	}

	// Rank ready channels by wait minus budget penalty. Others score zero and can outrank them.
	long last_round = observer->probe_update_time;
	if (observer_time_get() - last_round >= observer->configuration->probe_round_time)
	{
		real priorities[MAXIMUM_OBSERVER_CHANNELS];
		long indices[MAXIMUM_OBSERVER_CHANNELS];
		long active_count = 0;
		memset(priorities, 0, sizeof(priorities));
		observer->probe_count = 0;
		for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
		{
			s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[i];
			if (channel->state && channel->active)
			{
				indices[active_count++] = i;
				priorities[i] = network_observer_channel_get_probe_priority(observer, i);
			}
		}

		// Allow trials on a fraction of the active channels in this round, at least one and at most the maximum.
		long limit = observer_round(active_count * observer->configuration->probe_channel_fraction);
		// The original stores the limit before and after it is bounded.
		observer->probe_limit = limit;
		if (limit < 1)
			limit = 1;
		else if (limit > observer->configuration->maximum_probe_count)
			limit = observer->configuration->maximum_probe_count;
		observer->probe_limit = limit;
		{
			c_array_sorter sorter;
			// Process all active channels in priority order. Only new trials need a free slot.
			sorter.sort_4byte(indices, active_count, probe_priority_compare, priorities);
		}
		for (long i = 0; i < active_count; i++)
			network_observer_channel_update_probe(observer, indices[i]);
		network_observer_update_bandwidth_cycle(observer);

		// Channels whose successful trials still stand can compete for another probe.
		byte *probe_state_cursor = (byte *)observer->channels + offsetof(s_network_observer_channel, probe_state);
		long channels_left = MAXIMUM_OBSERVER_CHANNELS;
		do
		{
			s_observer_bandwidth_channel *channel =
				(s_observer_bandwidth_channel *)(probe_state_cursor - offsetof(s_network_observer_channel, probe_state));
			if (channel->state && channel->active && channel->probe_state == _network_observer_probe_succeeded)
			{
				channel->probe_state = _network_observer_probe_ready;
				channel->probe_failures = 0;
			}
			probe_state_cursor += sizeof(s_network_observer_channel);
		} while (--channels_left);
		observer->probe_update_time = observer_time_get();
	}

	// The measurement cycle can expire between probe rounds.
	network_observer_update_bandwidth_cycle(observer);
}

// Clears the owners and the pointers to the packet link and the registry of message types.
// network_observer_initialize sets up the channels, and network_observer_reset_bandwidth the estimates and shared budget.
// @retail 0x81440
s_network_observer::s_network_observer()
{
	packet_link = 0;
	protocol_registry = 0;
	memset(owners, 0, sizeof(owners));
}

// Returns the fastest configured packet rate that the channel's share covers, or the last and slowest if it covers none.
// This follows network_observer_packet_rate_for_budget but always uses the callback payload size.
// The optional cap, for an inactive callback, allows at most one packet every two frames.
static __forceinline real observer_budget_rate(s_network_observer *observer, long budget, bool cap_at_half_rate)
{
	real frame_rate = network_frame_rate();
	long payload_bytes = observer->configuration->callback_payload_bytes;
	real affordable_rate = (real)budget /
		(real)(payload_bytes * k_stream_bits_per_byte + k_vdp_overhead_bytes * k_stream_bits_per_byte);
	long rate_count = observer->configuration->packet_rate_count;
	real result = 0.0f;
	for (long i = 0; i < rate_count - 1; i++)
	{
		real rate = observer->configuration->rates[i] * frame_rate;
		if (affordable_rate >= rate)
		{
			result = rate;
			break;
		}
	}
	if (result == 0.0f)
		result = observer->configuration->rates[rate_count - 1] * frame_rate;
	if (cap_at_half_rate)
	{
		real maximum = frame_rate * k_half_frame_rate_scale;
		if (result > maximum)
			result = maximum;
	}
	return result;
}

// These loops advance a pointer to a field inside each channel.
// Offsets to the other fields are measured from that field to match the original's code.
#define CHANNEL_FIELD(type, pointer, stands_at, field) (*(type *)((pointer) + \
	((long)offsetof(s_network_observer_channel, field) - (long)offsetof(s_network_observer_channel, stands_at))))

// Lists the channels that share the budget and returns their count. Only established channels
// with a simulation callback qualify. The shared limits of the first channel_count slots are cleared on the way.
static __forceinline long network_observer_list_budget_channels(s_network_observer *observer, long *indices, long channel_count)
{
	long listed_count = 0;
	byte *shared_rate_cursor = (byte *)&observer->channels[0] + offsetof(s_network_observer_channel, shared_rate);
	for (long index = 0; index < channel_count; index++, shared_rate_cursor += sizeof(s_network_observer_channel))
	{
		CHANNEL_FIELD(long, shared_rate_cursor, shared_rate, shared_budget) = NONE;
		CHANNEL_FIELD(real, shared_rate_cursor, shared_rate, shared_rate) = k_unlimited_packet_rate;
		CHANNEL_FIELD(long, shared_rate_cursor, shared_rate, shared_burst) = NONE;
		if (CHANNEL_FIELD(long, shared_rate_cursor, shared_rate, state) == _network_observer_channel_state_established &&
			CHANNEL_FIELD(long, shared_rate_cursor, shared_rate, connection_index) != NONE &&
			link_connection_get(CHANNEL_FIELD(long, shared_rate_cursor, shared_rate, connection_index))->callback)
			indices[listed_count++] = index;
	}
	return listed_count;
}

// Returns the traffic in a window in units of 1,024 bits per second.
static __forceinline long network_statistics_get_kilobits_per_second(s_network_statistics *statistics)
{
	real rate = (real)statistics->total.bytes * statistics->rate_scale;
	rate *= k_bits_per_byte_real;
	rate *= 1.0f / k_bits_per_kilobit_real;
	return observer_round(rate);
}

// Adjusts the shared send budget and divides it equally among the established channels with simulation callbacks.
// Every budget_update_time it looks for congestion. Enough congested updates in a row can lower the budget, at
// most once per budget_reduction_wait_time and never below the minimum. Enough clear ones can raise it toward the
// ceiling. Inactive callbacks get at most one packet every two frames.
// With bandwidth control off, the shared limits are cleared, which means no limit.
// @retail 0x779f0
void network_observer_update_channel_budgets(s_network_observer *observer)
{
	if (observer_time_since(observer->budget_update_time) >= observer->configuration->budget_update_time)
	{
		bool congested = false;
		if (observer->bandwidth_control_enabled)
		{
			long sampled_channels = 0;
			long congested_channels = 0;
			// Count channels with too many late or lost packets. A channel whose window of samples covered too long
			// a time, when its newest sample came in, does not count.
			byte *sample_span_cursor = (byte *)&observer->channels[0] + offsetof(s_network_observer_channel, congestion_samples.elapsed);
			for (long channels_left = MAXIMUM_OBSERVER_CHANNELS; channels_left > 0;
				channels_left--, sample_span_cursor += sizeof(s_network_observer_channel))
			{
				if (CHANNEL_FIELD(long, sample_span_cursor, congestion_samples.elapsed, state) == _network_observer_channel_state_established &&
					CHANNEL_FIELD(long, sample_span_cursor, congestion_samples.elapsed, congestion_samples.elapsed) <=
						observer->configuration->maximum_sample_span_time)
				{
					sampled_channels++;
					if ((real)CHANNEL_FIELD(long, sample_span_cursor, congestion_samples.elapsed, congestion_samples.total) /
						(real)CHANNEL_FIELD(long, sample_span_cursor, congestion_samples.elapsed, congestion_samples.count) >=
						observer->configuration->late_message_fraction)
						congested_channels++;
				}
			}
			if (sampled_channels > 0 && (real)congested_channels / (real)sampled_channels >=
				observer->configuration->congested_channel_fraction)
				congested = true;
		}

		// Count consecutive updates in the same condition.
		if (congested)
		{
			observer->clear_tick_count = 0;
			long count = observer->congested_tick_count + 1;
			long limit = observer->configuration->maximum_check_count;
			observer->congested_tick_count = count > limit ? limit : count;
		}
		else
		{
			observer->congested_tick_count = 0;
			long count = observer->clear_tick_count + 1;
			long limit = observer->configuration->maximum_check_count;
			observer->clear_tick_count = count > limit ? limit : count;
		}

		// The original reads the enable byte again here and when it applies the new budget.
		if (*(volatile byte *)&observer->bandwidth_control_enabled)
		{
			s_network_statistics *statistics = &observer->statistics_sent;
			network_statistics_update(statistics);
			long rate = network_statistics_get_kilobits_per_second(statistics);
			if (observer->congested_tick_count >= observer->configuration->congested_check_count)
			{
				if (observer_time_since(observer->budget_reduction_time) >= observer->configuration->budget_reduction_wait_time)
				{
					// The new budget is the old floor or the send rate less a step, whichever is lower, but at least
					// the configured minimum. It becomes the floor too. The ceiling falls to the send rate only
					// if that rate is lower.
					long budget = observer->budget_floor;
					long reduced = rate - observer->configuration->congestion_reduction_step;
					long minimum = observer->configuration->minimum_shared_budget;
					if (budget > reduced)
						budget = reduced;
					budget = budget > minimum ? budget : minimum;
					observer->budget_floor = budget;
					observer->total_budget = budget;
					observer->budget_ceiling = observer->budget_ceiling > rate ? rate : observer->budget_ceiling;
					observer->budget_reduction_time = observer_time_get();
				}
			}
			else if (observer->clear_tick_count >= observer->configuration->uncongested_check_count)
			{
				// After a clear run the floor rises to the send rate if that rate is higher. The budget can grow
				// by a step while it stays a margin below the ceiling.
				if (rate > observer->budget_floor)
					observer->budget_floor = rate;
				// Grow from the budget if the last shared packet rate fell short of its targets, otherwise from
				// the send rate.
				// The reference keeps both branches adding in place to match the original's code.
				long budget;
				long &sum = budget;
				if (observer->is_rate_limited)
				{
					sum = observer->configuration->budget_growth_step;
					sum += observer->total_budget;
				}
				else
				{
					sum = observer->configuration->budget_growth_step;
					sum += rate;
				}
				if (budget > observer->total_budget && budget + observer->configuration->budget_growth_margin < observer->budget_ceiling)
				{
					observer->total_budget = budget;
					observer->clear_tick_count = 0;
				}
			}
		}

		// Clear the old shared limits of all channels, then divide the budget equally if bandwidth control is on.
		long indices[MAXIMUM_OBSERVER_CHANNELS];
		long channel_count = network_observer_list_budget_channels(observer, indices, MAXIMUM_OBSERVER_CHANNELS);
		if (channel_count > 0)
		{
			observer->budget_channel_count = channel_count;
			if (*(volatile byte *)&observer->bandwidth_control_enabled)
			{
				observer->channel_budget = (observer->total_budget << k_kilobit_shift) / channel_count;
				observer->active_channel_rate = observer_budget_rate(observer, observer->channel_budget, false);
				observer->inactive_channel_rate = observer_budget_rate(observer, observer->channel_budget, true);
				observer->is_rate_limited = packet_rate_is_below_limits(network_frame_rate(),
					observer->active_channel_rate, observer, true, true, false);
			}
			else
			{
				observer->channel_budget = NONE;
				observer->active_channel_rate = k_unlimited_packet_rate;
				observer->inactive_channel_rate = k_unlimited_packet_rate;
				observer->is_rate_limited = false;
			}
		}

		// Choose the packet rate for each simulation role and size the burst for its round trip.
		for (long j = 0; j < channel_count; j++)
		{
			s_network_observer_channel *channel = &observer->channels[indices[j]];
			s_link_connection *connection = link_connection_get(channel->connection_index);
			CHANNEL_MEMBER(long, channel, shared_budget) = observer->channel_budget;
			CHANNEL_MEMBER(real, channel, shared_rate) =
				connection->callback && connection->callback->active ?
					observer->active_channel_rate : observer->inactive_channel_rate;
			long budget = CHANNEL_MEMBER(long, channel, shared_budget);
			if (budget >= 0)
			{
				long delay = 0;
				if (connection->state == _link_connection_state_established &&
					(connection->flags & _link_connection_acknowledgement_stream_flag))
					delay = ((c_network_acknowledgement_stream *)
						network_acknowledgement_stream_get(connection->acknowledgement_stream_index))->m_round_trip_average;
				long deviation = 0;
				if (connection->state == _link_connection_state_established &&
					(connection->flags & _link_connection_acknowledgement_stream_flag))
					deviation = ((c_network_acknowledgement_stream *)
						network_acknowledgement_stream_get(connection->acknowledgement_stream_index))->m_round_trip_deviation;

				long burst = (delay + k_round_trip_deviations_per_burst * deviation) * budget / k_byte_rate_to_bit_rate;
				long minimum = observer->configuration->minimum_burst_bytes;
				CHANNEL_MEMBER(long, channel, shared_burst) = burst > minimum ? burst : minimum;
			}
			else
				CHANNEL_MEMBER(long, channel, shared_burst) = NONE;
		}
		observer->budget_update_time = observer_time_get();
	}
}

// Releases the connections before the network frees its connection pool, but keeps the channels so that
// network_observer_recreate_connections can reconnect them. The context is the observer.
// @retail 0x78880
void __stdcall network_observer_dispose_connections(void *context)
{
	s_network_observer *observer = (s_network_observer *)context;
	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		s_network_observer_channel *channel = &observer->channels[i];
		if (channel->state)
		{
			s_link_connection *connection = link_connection_get(channel->connection_index);
			if (connection->state > _link_connection_state_closed)
			{
				link_connection_close(connection, _link_connection_close_reason_disposed);
				network_observer_update_connection(observer, i);
			}
			link_connection_dispose(link_connection_get(channel->connection_index));
			channel->connection_index = NONE;
		}
	}
}

// Starts the channel's next address lookup, handshake or reconnection when its retry schedule allows.
// When a schedule runs out, the channel closes until the retry delay expires, an owner
// requests the channel again or an incoming handshake reopens it.
// @retail 0x776a0
void s_network_observer::channel_advance_connection(long channel_index)
{
	s_network_observer *observer = this;
	// Taking the address of the index keeps it on the stack across the recursive call below.
	long const *index_reference = &channel_index;
	s_network_observer_channel *channel = &observer->channels[*index_reference];
	if (!channel->state || channel->connection_index == NONE)
		return;
	s_link_connection *connection = link_connection_get(channel->connection_index);

	// When the retry delay expires, let every owner supply an address again.
	if (channel->state == _network_observer_channel_state_closed)
	{
		long started = channel->state_start_time;
		if (observer_time_get() - started >= observer->configuration->closed_channel_retry_time)
		{
			network_observer_set_channel_state(observer, _network_observer_channel_state_find_address, channel_index);
			channel->attempts = 0;
			channel->failed_owner_mask = 0;
			channel->owner_index = NONE;
			network_observer_channel_forget_address(observer, channel_index, false, _link_connection_close_reason_none);
			network_observer_channel_check_connect(observer, channel_index);
			network_observer_update_connection(observer, channel_index);
			observer->channel_advance_connection(channel_index);
		}
	}

	// From address_ready the handshake waits for an owner's request. A request from before a disconnect still counts.
	// An incoming handshake needs no request. A reconnection from reconnect_wait skips this test too.
	if (channel->state == _network_observer_channel_state_address_ready && (channel->flags & _network_observer_channel_requested_flag))
	{
		network_observer_set_channel_state(observer, _network_observer_channel_state_connect_wait, channel_index);
		channel->attempts = 0;
	}

	// Choose a retry schedule for the address, first connection or reconnection.
	if (channel->state == _network_observer_channel_state_find_address ||
		channel->state == _network_observer_channel_state_connect_wait ||
		channel->state == _network_observer_channel_state_reconnect_wait)
	{
		bool owner_allows_retry = false;
		long attempt_count;
		long *delays;
		if (channel->state == _network_observer_channel_state_find_address)
		{
			attempt_count = observer->configuration->address_attempt_count;
			delays = observer->configuration->address_delays;
		}
		else if (!(channel->flags & _network_observer_channel_was_connected_flag))
		{
			attempt_count = observer->configuration->connect_attempt_count;
			delays = observer->configuration->connect_delays;
		}
		else
		{
			attempt_count = observer->configuration->reconnect_attempt_count;
			delays = observer->configuration->reconnect_delays;
		}
		if (channel->attempts || (channel->flags & _network_observer_channel_was_connected_flag))
		{
			// Retries need a willing owner, as does the first attempt after a disconnect.
			for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
				if ((channel->owner_mask & (1 << i)) &&
					observer->owners[i].channel_owner->channel_may_retry_connection(channel_index,
						(channel->flags >> (long)_network_observer_channel_was_connected_bit) & 1))
					owner_allows_retry = true;
			if (!owner_allows_retry)
			{
				if (network_observer_channel_wind_down(observer, channel_index, _link_connection_close_reason_none))
				{
					network_observer_channel_forget_address(observer, channel_index, false, _link_connection_close_reason_none);
					network_observer_set_channel_state(observer, _network_observer_channel_state_closed, channel_index);
				}
				return;
			}
		}

		// Wait for this attempt to come due, or close the channel if the schedule ran out.
		short const &attempts = channel->attempts;
		channel->idle_start_time = 0;
		channel->blocked_start_time = 0;
		bool due;
		if (attempts >= 0 && attempts < attempt_count)
		{
			long delay = delays[attempts];
			due = network_clock_elapsed(channel->state_start_time) >= delay;
		}
		else
		{
			network_observer_channel_forget_address(observer, channel_index, false, _link_connection_close_reason_none);
			network_observer_set_channel_state(observer, _network_observer_channel_state_closed, channel_index);
			due = false;
		}

		// Resolve an address first. A later attempt starts the handshake.
		if (due)
		{
			if (channel->state == _network_observer_channel_state_find_address)
			{
				if (network_observer_channel_find_address(observer, channel_index))
					network_observer_set_channel_state(observer, _network_observer_channel_state_address_pending, channel_index);
				else
					network_observer_set_channel_state(observer, _network_observer_channel_state_closed, channel_index);
			}
			else
			{
				s_network_address_and_port *address = &channel->address;
				// The separate reference to the address stands to match the original's call.
				s_network_address_and_port *const &connect_address = address;
				link_connection_connect(connect_address, connection, true);
				if (channel->state == _network_observer_channel_state_connect_wait)
					network_observer_set_channel_state(observer, _network_observer_channel_state_connecting, channel_index);
				else
					network_observer_set_channel_state(observer, _network_observer_channel_state_reconnecting, channel_index);
			}
		}
	}
}

// Finds the machine and the session behind a network address (network_session_codecs.cpp).
bool transport_security_resolve_address(const s_network_address_and_port *address, long uses_local_addresses,
	long *index_out, XNKID *kid_out, XNKEY *key_out, XNADDR *xnaddr_out);

// Tells whether an address is the IPv4 loopback address (127.0.0.1), by which a machine reaches itself.
static __forceinline bool transport_address_is_this_machine(const s_network_address_and_port *address)
{
	if (address->address_length == k_ipv4_address_length)
		return address->ipv4_address == k_ipv4_loopback_address;
	return false;
}

// Answers another machine's request to connect. The address must be connected, the flags must be valid and
// neither may specify loopback. If the address resolves to the machine of an owned channel, its connection
// accepts the handshake. An open connection is replaced first if the host address changes, ignoring the port,
// or if the request's sequence differs from a known remote sequence.
// Any other request is refused, with its sequence number so that the sender can tell which attempt failed.
// Only the first handshake on a message stream gets a reply. A new connection that finds no room for a route sends
// neither reply nor refusal.
// @retail 0x785d0
void __stdcall network_observer_answer_connect_request(void *observer_pointer, s_network_address_and_port const *address, void const *message)
{
	// The original keeps the session ID and the refusal in the same place on its stack.
	union
	{
		XNKID session_id;
		s_network_message_connection_refusal refusal;
	} outcome;
	s_network_observer *observer = (s_network_observer *)observer_pointer;
	s_network_message_connection_request const *request = (s_network_message_connection_request const *)message;
	long refusal_reason;

	// Reject an unconnected address or a request meant for a local loopback connection.
	if (transport_security_get_connect_status(address) != _transport_connect_status_connected)
	{
		refusal_reason = _connect_refusal_address_not_ready;
		goto send_refusal;
	}
	{
		if (transport_address_is_this_machine(address))
			goto invalid_request;
		dword flags = request->flags;
		if (flags & _link_connection_loopback_flags)
			goto invalid_request;

		// Translate the sender's flags to this end, where near and far change places, and refuse flags that do
		// not fit together. Nothing else uses them. The channel's connection keeps the flags it was made with.
		dword connection_flags = 0;
		if (flags & _link_connection_far_end_flag)
			connection_flags |= _link_connection_near_end_flag;
		else
			connection_flags &= ~_link_connection_near_end_flag;
		if (flags & _link_connection_near_end_flag)
			connection_flags |= _link_connection_far_end_flag;
		else
			connection_flags &= ~_link_connection_far_end_flag;
		if (flags & _link_connection_unacknowledged_flag)
			connection_flags |= _link_connection_unacknowledged_flag;
		else
			connection_flags &= ~_link_connection_unacknowledged_flag;
		if (flags & _link_connection_acknowledgement_stream_flag)
			connection_flags |= _link_connection_acknowledgement_stream_flag;
		else
			connection_flags &= ~_link_connection_acknowledgement_stream_flag;
		if (flags & _link_connection_message_stream_flag)
			connection_flags |= _link_connection_message_stream_flag;
		else
			connection_flags &= ~_link_connection_message_stream_flag;
		if (flags & _link_connection_own_client_flag)
			connection_flags |= _link_connection_own_client_flag;
		else
			connection_flags &= ~_link_connection_own_client_flag;
		if (!link_connection_flags_valid(connection_flags))
		{
invalid_request:
			refusal_reason = _connect_refusal_invalid_request;
			goto send_refusal;
		}

		// Match the full machine address to a channel that still has at least one owner.
		long key_index;
		XNKEY key;
		XNADDR remote;
		if (transport_security_resolve_address(address, false, &key_index, &outcome.session_id, &key, &remote))
		{
			for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
			{
				s_network_observer_channel *channel = &observer->channels[index];
				if (channel->state && !memcmp(&remote, &channel->remote_address, sizeof(remote)) && channel->owner_mask)
				{
					s_link_connection *connection = link_connection_get(channel->connection_index);
					s_network_address_and_port previous;
					link_connection_get_address(connection, &previous);

					// Replace a live connection if the host address changes, ignoring the port, or a known sequence
					// changes.
					dword sequence_delta = (long)request->sequence - connection->remote_sequence;
					if (connection->state > _link_connection_state_closed)
					{
						if (!transport_address_is_equal(&previous, address, false))
						{
							XNKID old_id;
							XNADDR old_remote;
							long old_key_index;
							// Both queries run for unused results. Closing saves the old address.
							transport_security_resolve_address(&previous, false, &old_key_index, &old_id, NULL, &old_remote);
							transport_security_get_connect_status(&previous);
							link_connection_close(connection, _link_connection_close_reason_replaced);
						}
						else if (connection->remote_sequence != NONE && sequence_delta > 0)
							link_connection_close(connection, _link_connection_close_reason_replaced);
					}

					// The incoming address supplies the session ID. A missing registry key gives zeros and index NONE.
					if (connection->state <= _link_connection_state_closed)
					{
						transport_security_connect(address);
						channel->address = *address;
						channel->key_index = key_index;
						// The transport supplies the same eight bytes as an XNKID.
						channel->id = *(s_session_id *)&outcome.session_id;
						channel->key = key;
						channel->owner_index = NONE;
						link_connection_connect(address, connection, false);
						network_observer_set_channel_state(observer, _network_observer_channel_state_connecting, index);
						channel->attempts = 0;
						network_observer_update_connection(observer, index);
					}

					// Only the first handshake queues an establishment reply on the message stream.
					link_connection_establish(connection, request->sequence);
					network_observer_channel_check_connect(observer, index);
					network_observer_update_connection(observer, index);
					return;
				}
			}
		}
	}
	refusal_reason = _connect_refusal_unknown_machine;

send_refusal:
	// Echo the sequence so the sender can identify the refused attempt.
	outcome.refusal.receiver_sequence = request->sequence;
	outcome.refusal.reason = refusal_reason;
	network_message_out_of_band_queue(observer->out_of_band_sender, (long)address, _network_message_type_connect_refuse,
		sizeof(outcome.refusal), &outcome.refusal);
}

// Requests a connection to the remote machine if the channel has a connection slot.
// A closed channel skips its retry delay, but owners marked as failed stay excluded from the address search.
// The handshake still waits for the address and its own delay.
// @retail 0x76a40
void network_observer_request_channel(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->connection_index != NONE)
	{
		if (channel->state == _network_observer_channel_state_closed)
		{
			network_observer_set_channel_state(observer, _network_observer_channel_state_find_address,
				channel_index);
			channel->attempts = 0;
		}
		channel->flags |= _network_observer_channel_requested_flag;
		network_observer_channel_check_connect(observer, channel_index);
		network_observer_update_connection(observer, channel_index);
		observer->channel_advance_connection(channel_index);
	}
}

// Runs the observer for one frame, before the connections send their packets. A channel without owners is wound down.
// For every channel still in use it follows the address and connection and starts the lookup or handshake that is due.
// It closes the connection after sustained sending and prolonged silence from the peer. It also updates the one-time
// quality of service lookup. Then it adjusts the limits for game traffic and voice.
// @retail 0x75da0
void network_observer_update(s_network_observer *observer)
{
	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		s_network_observer_channel *channel = &observer->channels[i];
		if (channel->state)
		{
			if (!channel->owner_mask &&
				network_observer_channel_wind_down(observer, i, _link_connection_close_reason_channel_unused))
				network_observer_channel_dispose(observer, i);
			if (channel->state)
			{
				network_observer_channel_check_connect(observer, i);
				network_observer_update_connection(observer, i);
				observer->channel_advance_connection(i);
				network_observer_check_channel_activity(observer, i);
				network_observer_channel_update_qos_lookup(observer, i);
			}
		}
	}
	network_observer_update_channel_budgets(observer);
	network_observer_control_bandwidth(observer);
	network_observer_set_voice_restriction(observer);
}

// Gives every channel a new connection to the same machine after the pool of connections has been set up again.
// The usual rules for requests and retries decide when it connects. A channel for which the pool has no
// connection closes and cannot retry until it gets a connection slot.
// @retail 0x78900
void network_observer_recreate_connections(s_network_observer *observer)
{
	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		s_network_observer_channel *channel = &observer->channels[i];
		if (channel->state)
		{
			XNADDR const *address = &channel->remote_address;
			char name[k_connection_name_capacity];
			format_connection_name(address, name, sizeof(name), false);
			long connection_index = link_connection_allocate((long)name, k_observer_connection_flags);
			channel->connection_index = connection_index;
			if (connection_index != NONE)
				link_connection_get(connection_index)->owner = observer;
			network_observer_channel_check_connect(observer, i);
			network_observer_update_connection(observer, i);
			observer->channel_advance_connection(i);
		}
	}
}
