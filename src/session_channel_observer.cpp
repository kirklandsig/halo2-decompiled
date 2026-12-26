// @flags /O2 /Ob1 /arch:SSE /Gr
/* Sessions and the simulation share a channel to each remote machine. The network observer
   keeps the channels connected and reports changes to their owners. It uses packet loss
   and delay to adjust send rates and limit how many players receive voice directly. */

#include "base_definitions.h"
#include "globals.h"
#include "session_channel_observer.h"
#include "slot_handler.h"
#include "network_session_records.h"
#include "network_configuration_records.h"
#include "real_math_types.h"
#include "network_voice.h"
#include "network_streams.h"
#include "network_message_types.h"
#include "network_connection_messages.h"
#include "party_and_match_sessions.h"
#include <xtl.h>
#include <string.h>
#include <float.h>
#include "network_session_codecs.h"
#include "session_message_dispatch.h"
#include "record_pool.h"
#include "out_of_band_packets.h"
#include "link_connection.h"
#include "network_qos.h"
#include "link_endpoints_and_routes.h"
#include "main_frame_timing.h"
#include "string_format_and_virtual_memory.h"
#include "x87_round.h"

/* The observer's connections use both streams and the connection's own client. */
enum
{
	k_send_window_bytes = 512 * 32,         /* all of a message stream's fragments */
	k_initial_budget_ceiling = 1024,        /* kilobits per second */
	k_bytes_per_millisecond = 8000          /* one is 8,000 bits per second: from a rate and a time to bytes */
};

enum
{
	k_observer_connection_flags = _link_connection_acknowledgement_stream_flag | _link_connection_message_stream_flag |
		_link_connection_own_client_flag
};

bool transport_security_find_address(long key_index, long local, word port, const XNADDR *xnaddr, s_network_address_and_port *address);

// During a network update the sessions and the observer share one timestamp in milliseconds.
// Between updates the clock follows the system tick count.
// @retail 0x75870
long network_clock_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

// @retail 0x75890
long network_clock_elapsed(long time)
{
	long now;
	if (g_network_time_is_fixed)
		now = g_network_time_fixed_value;
	else
		now = GetTickCount();
	return now - time;
}

struct s_network_session_list;
s_network_session_list *g_session_channel_session_list;

/* Clock synchronization uses the live tick count plus the session offset, even when
   network time is fixed. The result is milliseconds since the session started, or zero
   if the session or its offset is unavailable. */
// @retail 0x758c0
long network_session_time_since_start(const s_session_id *session_id)
{
	long result = 0;
	s_network_session_list *manager = g_session_channel_session_list;
	if (manager)
	{
		c_network_game_session *session = network_session_manager_find_session(manager, session_id);
		if (session && session->has_clock_offset)
			result = GetTickCount() + session->clock_offset_ticks;
	}
	return result;
}

/* A simulation view sets the active flag when the local machine runs the authoritative simulation. */
struct s_link_connection_owner
{
	byte unknown00[0x30];
	bool active;
};

// @retail 0x75910
bool link_connection_owner_active(s_link_connection *connection)
{
	s_link_connection_owner *owner = (s_link_connection_owner *)connection->callback;
	return owner && owner->active;
}

inline __declspec(noinline) bool link_connection_get_address(s_link_connection *connection, s_network_address_and_port *address);

// A closed connection still holds its last address. Free and newly allocated slots have none.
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

// Passing NONE disables the owner's credentials but leaves the stored ID and key in place.
// @retail 0x75a90
void network_observer_set_owner_key(s_network_observer *observer, long owner, long key_index, const byte *key, const s_session_id *id, long local)
{
	if (key_index != NONE)
	{
		observer->owners[owner].key_index = key_index;
		s_network_observer_owner *record = &observer->owners[owner];
		record->local = local;
		record->id = *id;
		*(XNKEY *)record->key = *(const XNKEY *)key;
	}
	else
	{
		observer->owners[owner].key_index = NONE;
	}
}

// @retail 0x75ce0
long network_observer_find_channel(s_network_observer *observer, long owner, long remote_index)
{
	long result = NONE;

	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		s_network_observer_channel *channel = &observer->channels[i];
		if (channel->state && channel->connection_index == remote_index && (channel->owner_mask & (1 << owner)))
		{
			result = i;
			break;
		}
	}
	return result;
}

// Session members identify a machine by the six hardware address bytes in its full address.
// @retail 0x75d30
long network_observer_find_channel_by_machine(s_network_observer *observer, long owner, const s_machine_address *address)
{
	long result = NONE;
	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		if (observer->channels[i].state && (observer->channels[i].owner_mask & (1 << owner)))
		{
			s_network_observer_channel *channel = &observer->channels[i];
			s_machine_address machine = *(s_machine_address *)(((const XNADDR *)channel->remote_id)->abEnet);
			if (memcmp(address, &machine, sizeof(machine)) == 0)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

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

/* The owner supplies the session credentials for the remote machine. Success means the
   connection attempt has started. On failure only the address is cleared. */
// @retail 0x783d0
bool network_observer_get_owner_address(s_network_observer *observer, long owner, const XNADDR *xnaddr,
	s_network_address_and_port *address, long *key_index, s_session_id *id, XNKEY *key)
{
	bool result = false;
	if (observer->owners[owner].active && observer->owners[owner].key_index != NONE)
	{
		s_network_address_and_port secure_address;
		if (transport_security_find_address(observer->owners[owner].key_index, observer->owners[owner].local, k_connection_port,
			xnaddr, &secure_address) && transport_security_connect(&secure_address))
		{
			*address = secure_address;
			*key_index = observer->owners[owner].key_index;
			*id = observer->owners[owner].id;
			*key = *(XNKEY *)observer->owners[owner].key;
			result = true;
		}
	}
	if (!result)
		memset(address, 0, sizeof(*address));
	return result;
}

// Out-of-band messages can use an address from the owner before the link is established.
// Queuing a message on the stream clears the waiting bit for that message type.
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
				if (!network_observer_get_owner_address(observer, owner, (const XNADDR *)channel->remote_id, &address, &key_index, &id, &key))
					return;
			}
			network_message_of_band_queue(observer->link, (long)&address, message_type, message_size, (void *)message);
		}
		else if (connection->state > _link_connection_state_closed)
		{
			unsigned __int64 bit = (unsigned __int64)1 << message_type;
			if (channel->message_mask & bit)
				channel->message_mask &= ~bit;
			message_stream_queue_message(network_message_stream_get(connection->message_stream_index), message_type, message_size, message);
		}
	}
}

// A true result tells the caller to defer the message. On an established connection, a new
// message waits until a quarter of the send window is free, a marked one for three quarters.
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
			if (!(channel->message_mask & ((unsigned __int64)1 << message_type)))
				result = link_connection_send_capacity(connection) * 4 < k_send_window_bytes;
			else
				result = link_connection_send_capacity(connection) * 4 < 3 * k_send_window_bytes;
		}
	}
	return result;
}

// @retail 0x76930
void network_observer_mark_message(s_network_observer *observer, long owner, long channel_index, long message_type)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];

	if (channel->connection_index != NONE && link_connection_get(channel->connection_index)->state == _link_connection_state_established)
	{
		unsigned __int64 bit = (unsigned __int64)1 << message_type;
		if (!(channel->message_mask & bit))
			channel->message_mask |= bit;
	}
}

/* network_clock_now, for the places where the original has it written out. */
static inline long observer_time_get(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

// Retry delays run from the last change of state. A channel that closes tells every owner,
// even though the observer keeps its slot for a retry.
// @retail 0x77330
void network_observer_set_channel_state(s_network_observer *observer, long state, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->state != state)
	{
		channel->state = state;
		channel->time = observer_time_get();
		if (channel->state == _network_observer_channel_state_closed)
		{
			for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
			{
				if (channel->owner_mask & (1 << i))
					observer->owners[i].active->channel_closed(channel_index);
			}
		}
	}
}

// The bandwidth estimate needs both the peak and smoothed rates in bits per second.
// The ratio is the fraction of completed measurement periods that were unconstrained.
// @retail 0x75c80
bool network_observer_get_bandwidth(s_network_observer *observer, long *peak_bandwidth, real *ratio, long *smoothed_bandwidth)
{
	bool result = false;
	if (observer->peak_bandwidth != NONE && observer->smoothed_bandwidth != NONE)
	{
		long count = observer->constrained_period_count;
		if (observer->unconstrained_period_count + count > 0)
		{
			real fraction = (real)observer->unconstrained_period_count / (real)(observer->unconstrained_period_count + count);
			*peak_bandwidth = observer->peak_bandwidth;
			*ratio = fraction;
			*smoothed_bandwidth = observer->smoothed_bandwidth;
			result = true;
		}
	}
	return result;
}

// A false result lets a peer consider a new host. The test returns false if the connection
// is not established or if reliable sends are recent but acknowledgements are overdue.
// @retail 0x769a0
bool network_observer_channel_is_responsive(s_network_observer *observer, long owner, long channel_index)
{
	s_network_observer *const *observer_reference = &observer;
	s_network_observer_channel *channel = &(*observer_reference)->channels[channel_index];
	bool result = false;
	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state == _link_connection_state_established)
		{
			long last = connection->timers[1].time;
			long since = observer_time_get() - last;
			long time = 0;
			if (connection->state > _link_connection_state_closed)
				time = connection->timers[4].time;
			long now = observer_time_get();
			if (since < observer->configuration->reliable_send_recency_time && now - time >= observer->configuration->acknowledgement_wait_time)
				result = false;
			else
				result = true;
		}
	}
	return result;
}

/* Silence closes the connection only while this machine keeps sending packets.
   A break in sending restarts the wait for sustained traffic. */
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
				long last = connection->timers[0].time;
				if (observer_time_get() - last < observer->configuration->recent_send_time)
				{
					long since_activity = network_clock_elapsed(channel->activity_start_time);
					long connection_state = connection->state;
					long last_receive_time = 0;
					if (connection_state > _link_connection_state_closed)
						last_receive_time = connection->timers[3].time;
					long since_timer = network_clock_elapsed(last_receive_time);
					if (since_activity >= observer->configuration->sustained_send_time && since_timer >= observer->configuration->receive_silence_time)
						link_connection_close(connection, _link_connection_close_reason_peer_silent);
					return;
				}
			}
		}
		channel->activity_start_time = observer_time_get();
	}
}

/* network_clock_elapsed, for the same reason. */
static inline long observer_time_since(long time)
{
	return observer_time_get() - time;
}

/* An unused channel can drain queued messages until its idle time runs out. The observer
   closes the connection once all 16 KiB of the send window are free. It gives up on the
   channel if the address disappears or the channel stays blocked too long. */
// @retail 0x77580
bool network_observer_channel_stalled(s_network_observer *observer, long channel_index, long reason)
{
	bool stalled = false;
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
				stalled = true;
				goto finish_stall_check;
			}
	}
	else
	{
		channel->blocked_start_time = 0;
		if (expired)
			{
				stalled = true;
				goto finish_stall_check;
			}
	}
	if (!transport_address_is_set(&channel->address))
		{
			stalled = true;
			goto finish_stall_check;
		}
finish_stall_check:
	return stalled;
}

/* An unset address returns zero. Status 1 means the connection is pending and 2 means it is ready. */
// @retail 0x78580
long network_observer_channel_connect_status(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	long result = 0;
	if (transport_address_is_set(&channel->address))
		result = transport_security_get_connect_status(&channel->address);
	return result;
}

// Gets the bandwidth, in bits per second, that a channel needs to send so many packets per second.
// @retail 0x78150
long network_observer_scaled_size(s_network_observer *observer, bool has_callback, real packets_per_second)
{
	long payload_bytes = has_callback ? observer->configuration->callback_payload_bytes : observer->configuration->standard_payload_bytes;
	return real_to_long((real)(payload_bytes * 8 + k_packet_overhead_bytes * 8) * packets_per_second);
}

/* The observer closes the connection and flushes pending messages before clearing the address.
   Marking the owner excludes it from address searches until the channel clears its owner flags. */
// @retail 0x784a0
void network_observer_channel_forget_address(s_network_observer *observer, long channel_index, bool mark_owner, long reason)
{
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
		network_message_gateway_send_pending_messages_to_address((s_network_message_gateway *)observer->link, address);
		if (mark_owner && channel->owner_index >= 0 && channel->owner_index < MAXIMUM_OBSERVER_OWNERS)
			channel->owner_flags |= 1 << channel->owner_index;
		dword ipv4_address;
		if (transport_address_to_secure_xnet_ip(address, &ipv4_address))
			XNetConnect(*(IN_ADDR *)&ipv4_address);
		memset(address, 0, sizeof(*address));
	}
}

/* Both the connection and any outstanding probe must be released before the slot is reused. */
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
	memset(channel, 0, sizeof(*channel));
	channel->connection_index = NONE;
	channel->qos_handle = NONE;
}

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

/* Waits for the address to connect. A failed attempt counts against the retry
   limit. Losing a previously connected address starts a fresh series of attempts. */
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

/* The channel keeps a pending or connected address. Otherwise it tries each remaining
   owner in turn until one can start a connection to the remote machine. */
// @retail 0x78330
bool network_observer_channel_find_address(s_network_observer *observer, long channel_index)
{
	volatile bool result = false;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	long status = network_observer_channel_connect_status(observer, channel_index);
	if (status > _transport_connect_status_idle && status <= _transport_connect_status_connected)
		return true;
	network_observer_channel_forget_address(observer, channel_index, false, _link_connection_close_reason_none);
	for (long owner = 0; owner < MAXIMUM_OBSERVER_OWNERS; owner++)
	{
		if ((channel->owner_mask & (1 << owner)) && !(channel->owner_flags & (1 << owner)) &&
			network_observer_get_owner_address(observer, owner, (const XNADDR *)channel->remote_id, &channel->address, &channel->key_index, &channel->id, &channel->key))
		{
			channel->owner_index = owner;
			return true;
		}
	}
	return result;
}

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

/* The original looks the channel up and does nothing with it. */
// @retail 0x76640
void s_network_observer::packet_arrived(long connection_index, long size)
{
	long channel_index = network_observer_find_channel_by_connection(this, connection_index);
}

/* All packets count toward the shared send rate. Only active channels track their own budget. */
// @retail 0x76670
void s_network_observer::packet_sent(long connection_index, long size, bool wrote)
{
	long channel_index = network_observer_find_channel_by_connection(this, connection_index);
	network_statistics_add(&statistics_sent, size);
	if (channels[channel_index].active)
	{
		channels[channel_index].sent_bytes += size;
		if (wrote)
			channels[channel_index].budget_limited = true;
	}
}

void network_observer_channel_receive_sample(s_network_observer *observer, long index, long bytes, long delay, long stream_delay);

// The link reports an acknowledgement here. The size counts bytes the peer received,
// and the delay measures the round trip in milliseconds.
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
		if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_acknowledgement_stream_flag))
			stream_delay = ((c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index))->m_round_trip_average;
		network_observer_channel_receive_sample(this, channel_index, size, delay, stream_delay);
	}
}

void network_observer_channel_record_outcome(s_network_observer *observer, long index, bool received);

// The loss window counts missing packets. The congestion window also counts late replies.
// Only loss feeds the channel's immediate decision to back off.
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

static inline bool observer_voice_enabled(void)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = g_voice_globals.mode != _voice_mode_off;
	return result;
}

// With target set, the caller only asks whether voice routes to this member. Otherwise
// a successful lookup also reports how many bytes the queued voice needs.
// @retail 0x76520
bool network_observer_channel_has_voice(long channel_index, bool target, long *bandwidth)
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
			if (target)
				result = voice_member_is_route_target(member);
			else if (voice_member_has_channel(member))
			{
				result = true;
				*bandwidth = voice_member_get_bandwidth(member);
			}
		}
	}
	return result;
}

/* A channel to or from the host gets a priority packet after the idle limit for reliable
   sends. Any owner can identify the channel as a host link. */
// @retail 0x77940
bool network_observer_channel_has_host(s_network_observer *observer, long channel_index)
{
	bool result = false;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state >= _link_connection_state_establishing)
		{
			long time = 0;
			if (connection->state > _link_connection_state_closed)
				time = connection->timers[1].time;
			if (observer_time_get() - time >= observer->configuration->host_send_idle_time)
			{
				for (long owner = 0; owner < MAXIMUM_OBSERVER_OWNERS; owner++)
				{
					if ((channel->owner_mask & (1 << owner)) && observer->owners[owner].active->channel_is_host_or_local(channel_index))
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

static inline void observer_statistics_reset(s_network_statistics *statistics);

// A new local sequence tells the owners
// that the old connection ended, even if its replacement is already established.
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
			// Follow the connection from one state to the next.
			switch (channel->state)
			{
			case _network_observer_channel_state_closed: break;
			case _network_observer_channel_state_find_address: break;
			case _network_observer_channel_state_address_pending: break;
			case _network_observer_channel_state_address_ready: break;
			case _network_observer_channel_state_connect_wait: break;
			case _network_observer_channel_state_connecting:
			case _network_observer_channel_state_reconnecting:
				if (connection->state == _link_connection_state_established)
					network_observer_set_channel_state(observer, _network_observer_channel_state_established, channel_index);
				else if (connection->state <= _link_connection_state_closed)
				{
					switch (connection->close_reason)
					{
					case _link_connection_close_reason_host_unreachable:
						// The test below then waits to reconnect and counts one attempt.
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
			case _network_observer_channel_state_reconnect_wait: break;
			default: __assume(0);
			}
		}
		else
		{
			network_observer_channel_forget_address(observer, channel_index, true, _link_connection_close_reason_none);
			network_observer_set_channel_state(observer, _network_observer_channel_state_closed, channel_index);
		}
	state_updated:
		// Tell the owners that the connection they know of has ended.
		if (channel->flags & _network_observer_channel_connected_flag)
		{
			if (!connection || connection->state != _link_connection_state_established || connection->local_sequence != channel->local_sequence)
			{
				for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
					if (channel->owner_mask & (1 << i))
						observer->owners[i].active->channel_connection_changed(channel_index, channel->local_sequence, false);
				channel->flags &= ~_network_observer_channel_connected_flag;
				channel->local_sequence = NONE;
			}
		}
		// Start to measure a new connection, and tell the owners of it.
		if (!(channel->flags & _network_observer_channel_connected_flag) && channel->state == _network_observer_channel_state_established)
		{
			channel->activity_start_time = observer_time_get();
			observer_statistics_reset(&channel->statistics_sent);
			observer_statistics_reset(&channel->statistics_received);
			network_samples_reset(&channel->loss_samples);
			network_samples_reset(&channel->congestion_samples);
			*(long *)((byte *)channel + offsetof(s_network_observer_channel, shared_budget)) = NONE;
			*(long *)((byte *)channel + offsetof(s_network_observer_channel, shared_burst)) = NONE;
			*(real *)((byte *)channel + offsetof(s_network_observer_channel, shared_rate)) = -1.0f;
			/* Both send clocks start one second in the past so the first packet can go out. */
			*(long *)((byte *)channel + offsetof(s_network_observer_channel, last_send_time)) = observer_time_get() - 1000;
			long refresh = g_video_refresh_rate;
			if (refresh <= 0)
				refresh = k_default_video_refresh_rate;
			/* The two halves of the refresh counter form one 64-bit count. */
			*(__int64 *)((byte *)channel + offsetof(s_network_observer_channel, last_send_vblank_count)) = *(__int64 *)&g_main_time_last_frame_vblank_count - refresh;
			channel->flags |= _network_observer_channel_connected_flag | _network_observer_channel_was_connected_flag;
			channel->local_sequence = connection->local_sequence;
			for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
				if (channel->owner_mask & (1 << i))
					observer->owners[i].active->channel_connection_changed(channel_index, channel->local_sequence, true);
		}
	}
}

static inline void observer_statistics_initialize(s_network_statistics *statistics, long interval)
{
	statistics->interval = interval;
	statistics->period = statistics->interval / NUMBER_OF_STATISTICS_SAMPLES;
	statistics->rate_scale = 1000.0f / statistics->interval;
	observer_statistics_reset(statistics);
}

/* New channels append the hardware address to the dotted IP address.
   Recreated connections use just the IP address. The byte swap matches the original's code. */
static __forceinline char *format_title_address(const XNADDR *address, char *string, long length, bool include_hardware)
{
	XNADDR remote = *address;
	byte const *hardware = remote.abEnet;
	dword ip = remote.ina.s_addr;
	ip = (((ip & 0xff0000) | (ip >> 16)) >> 8) | (((ip << 16) | (ip & 0xff00)) << 8);
	string_format_bounded(string, length, "%hd.%hd.%hd.%hd", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
	if (include_hardware)
		string_append_formatted(string, length, "!MAC=%02X:%02X:%02X:%02X:%02X:%02X", hardware[0], hardware[1], hardware[2], hardware[3], hardware[4], hardware[5]);
	return string;
}

// Owners share a channel when the full remote address matches. A new address gets a free
// slot or, if all slots are in use, the first channel that has lost all its owners.
// @retail 0x76aa0
long network_observer_attach_channel(s_network_observer *observer, long owner_index, const XNADDR *address)
{
	long i = 0;
	s_network_observer_channel *channel_list = observer->channels;
	long result = NONE;
	for (; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		if (channel_list[i].state && !memcmp(address, channel_list[i].remote_id, sizeof(*address)))
		{
			result = i;
			break;
		}
	}
	// Find a free slot, or free one that no owner uses any more.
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
		// Start the new channel with a connection of its own.
		if (index != NONE)
		{
			s_network_observer *monitor = observer;
			s_network_observer_channel *channel = &monitor->channels[index];
			char name[256];
			format_title_address(address, name, sizeof(name), true);
			long connection_index = link_connection_allocate((long)name, k_observer_connection_flags);
			if (connection_index != NONE)
			{
				channel->connection_index = connection_index;
				link_connection_get(connection_index)->owner = (c_connection_owner *)monitor;
				channel->state = _network_observer_channel_state_find_address;
				channel->time = observer_time_get();
				channel->local_sequence = NONE;
				memcpy(channel->remote_id, address, sizeof(*address));
				channel->activity_start_time = observer_time_get();
				channel->idle_start_time = 0;
				channel->blocked_start_time = 0;
				observer_statistics_initialize(&channel->statistics_sent, monitor->configuration->traffic_window_time);
				observer_statistics_initialize(&channel->statistics_received, monitor->configuration->traffic_window_time);
				channel->loss_samples.count = monitor->configuration->outcome_sample_count;
				network_samples_reset(&channel->loss_samples);
				channel->congestion_samples.count = monitor->configuration->outcome_sample_count;
				network_samples_reset(&channel->congestion_samples);
				channel->attempts = 0;
				channel->owner_flags = 0;
				channel->owner_index = NONE;
				network_observer_channel_forget_address(monitor, index, false, _link_connection_close_reason_none);
				result = index;
			}
		}
	}
	// Add the owner, and tell it if the channel is connected already.
	if (result != NONE)
	{
		s_network_observer *monitor = observer;
		s_network_observer_channel *channel = &monitor->channels[result];
		channel->owner_mask |= (byte)(1 << owner_index);
		if (channel->flags & _network_observer_channel_connected_flag)
			monitor->owners[owner_index].active->channel_connection_changed(result, channel->local_sequence, true);
	}
	return result;
}

/* Packet rates use 25 game frames per second on a 50 Hz display and 30 on other displays. */
static inline real network_frame_rate(void)
{
	long refresh = g_video_refresh_rate;
	if (refresh <= 0)
		refresh = k_default_video_refresh_rate;
	return refresh == 50 ? 25.0f : 30.0f;
}

/* The budget in bits per second selects the first configured packet rate it can cover,
   falling back to the last rate. The optional cap allows one packet every two frames. */
// @retail 0x78090
real network_observer_rate_for_size(s_network_observer *observer, long size, bool large, bool limit)
{
	real frame_rate = network_frame_rate();
	long count = large ? observer->configuration->callback_payload_bytes : observer->configuration->standard_payload_bytes;
	real ratio = (real)size / (real)(count * 8 + k_packet_overhead_bytes * 8);
	long rate_count = observer->configuration->packet_rate_count;
	real result = 0.0f;
	for (long i = 0; i < rate_count - 1; i++)
	{
		real rate = observer->configuration->rates[i] * frame_rate;
		if (ratio >= rate)
		{
			result = rate;
			break;
		}
	}
	if (result == 0.0f)
		result = observer->configuration->rates[rate_count - 1] * frame_rate;
	if (limit)
	{
		real maximum = frame_rate * 0.5f;
		if (result > maximum)
			result = maximum;
	}
	return result;
}

/* The configured target is a fraction of the frame rate. The separate frame rate
   test can use half the frame rate without changing that target. */
PRIVATE __forceinline bool packet_rate_is_below_limits(real frame_rate, real rate, s_network_observer *observer,
	bool check_configured, bool check_frame_rate, bool half)
{
	bool below_limit = false;
	if (check_configured && rate + 0.0001f < observer->configuration->target_frame_fraction * frame_rate)
		below_limit = true;
	if (check_frame_rate)
	{
		if (half)
			frame_rate *= 0.5f;
		if (rate + 0.0001f < frame_rate)
			below_limit = true;
	}
	return below_limit;
}

// @retail 0x78190
bool network_observer_rate_below(s_network_observer *observer, real rate, bool check_configured, bool check_frame_rate, bool half)
{
	real frame_rate = network_frame_rate();
	return packet_rate_is_below_limits(frame_rate, rate, observer, check_configured, check_frame_rate, half);
}

/* A probe tries the next higher configured packet rate. If none is higher, the minimum
   still applies, subject to the optional cap of one packet every two frames. */
// @retail 0x78210
real network_observer_rate_above(s_network_observer *observer, real minimum, bool limit)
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
	if (limit)
	{
		real maximum = frame_rate * 0.5f;
		if (result > maximum)
			result = maximum;
	}
	return result;
}

// The observer clears all channel slots and starts with bandwidth control disabled.
// @retail 0x75970
bool network_observer_initialize(s_network_observer *observer, void *packet_link, s_network_observer_configuration *configuration, void *protocol_registry, void *link)
{
	observer->packet_link = packet_link;
	observer->protocol_registry = protocol_registry;
	observer->link = link;
	observer->configuration = configuration;
	memset(observer->owners, 0, sizeof(observer->owners));
	network_statistics_initialize(&observer->statistics_sent, observer->configuration->traffic_window_time);
	observer->cycle_reset_pending = true;
	observer->undo_probes_pending = false;
	observer->should_sample_ceiling = false;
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

/* The total delivery rate in bits per second can raise the smoothed estimate but cannot lower it.
   The ratio of qualifying channels to active channels must stay above the
   threshold for a full period before the observer counts that period as unconstrained. */
// @retail 0x77f90
void network_observer_update_bandwidth(s_network_observer *observer, long delivery_rate, long active_channel_count, long qualifying_channel_count)
{
	if (active_channel_count > 0)
	{
		bool over;
		if ((real)qualifying_channel_count > (real)active_channel_count * observer->configuration->qualifying_channel_fraction)
			over = true;
		else
			over = false;
		if (observer->period_start_time == NONE || observer->is_unconstrained != over)
		{
			observer->is_unconstrained = over;
			observer->period_start_time = observer_time_get();
		}
		if (observer_time_since(observer->period_start_time) >= observer->configuration->measurement_hold_time)
		{
			observer->counts4e18[observer->is_unconstrained]++;
			observer->period_start_time = observer_time_get();
		}
	}
	if (delivery_rate > observer->peak_bandwidth)
		observer->peak_bandwidth = delivery_rate;
	if (observer->smoothed_bandwidth != NONE && delivery_rate > observer->smoothed_bandwidth)
		observer->smoothed_bandwidth += (delivery_rate - observer->smoothed_bandwidth) >> observer->configuration->bandwidth_smoothing_shift;
}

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

static inline void observer_channel_clear_flag48c(s_network_observer_channel *channel)
{
	if (channel->active)
		channel->active = false;
}

/* The shared budget starts at the estimated rate less a reserve, in units of 1,024 bits
   per second. Active channels get fresh limits on the next bandwidth update. */
// @retail 0x75af0
void network_observer_reset_bandwidth(s_network_observer *observer)
{
	observer->budget_floor = observer->configuration->minimum_shared_budget;
	observer->budget_ceiling = k_initial_budget_ceiling;
	observer->is_unconstrained = false;
	observer->peak_bandwidth = NONE;
	observer->smoothed_bandwidth = NONE;
	observer->period_start_time = NONE;
	memset(observer->counts4e18, 0, sizeof(observer->counts4e18));
	observer_statistics_reset(&observer->statistics_sent);
	observer->total_budget = observer->estimated_bandwidth / 1024 - observer->configuration->initial_budget_reserve;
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

/* The first owner with session credentials supplies them for a single quality of service
   probe. The channel discards the reply data before releasing the probe. */
// @retail 0x77480
void network_observer_channel_probe(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->state && channel->qos_handle == NONE && !(channel->flags & _network_observer_channel_probed_flag))
	{
		for (long owner = 0; owner < MAXIMUM_OBSERVER_OWNERS; owner++)
		{
			if ((channel->owner_mask & (1 << owner)) && observer->owners[owner].key_index != NONE)
			{
				s_qos_target target;
				*(s_session_id *)&target.session_id = observer->owners[owner].id;
				target.key = *(XNKEY *)observer->owners[owner].key;
				target.address = *(XNADDR *)channel->remote_id;
				channel->qos_handle = qos_lookup(_qos_lookup_eight_probes, 1, NONE, &target);
				break;
			}
		}
	}
	long handle = channel->qos_handle;
	if (handle != NONE && qos_is_complete(handle))
	{
		s_qos_result *result = &channel->probe_metrics;
		s_qos_result *const *result_reference = &result;
		if (qos_target_result(handle, 0, *result_reference))
		{
			channel->flags |= _network_observer_channel_probe_valid_flag;
			channel->probe_metrics.data = NULL;
			channel->probe_metrics.data_size = 0;
		}
		qos_release(channel->qos_handle);
		channel->qos_handle = NONE;
		channel->flags |= _network_observer_channel_probed_flag;
	}
}

/* An s_network_observer_channel as the functions see it that measure bandwidth. The type of its own keeps the
   order in which the original adds up the addresses. The names are those of the channel, and the first two
   samples are count and total of loss_samples. */
struct s_observer_bandwidth_channel
{
	long state;
	byte other_fields[0xc - 4];
	long connection_index;
	byte connection_fields[0x250 - 0x10];
	long sample_count;
	byte loss_sample_fields[0x358 - 0x254];
	long sample_losses;
	byte sample_and_share_fields[0x48c - 0x35c];
	bool active;
	bool wanted;
	bool has_callback;
	bool callback_active;
	bool callback_inactive;
	byte unknown491[3];
	long budget;
	long burst;
	real rate;
	bool rate_limited;
	bool budget_limited;
	bool burst_limited;
	byte unknown4a3;
	long sent_bytes;
	long received_bytes;
	long stream_delay;
	long smoothed_delay;
	long smoothed_interval;
	long loss_count;
	dword loss_window;
	bool backoff;
	byte unknown4c1[3];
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
};

static __forceinline long observer_channel_rate_plus_margin(s_observer_bandwidth_channel *channel, s_network_observer_configuration *configuration)
{
	long sent_rate = channel->measured_sent_rate;
	long higher_rate = channel->measured_received_rate;
	higher_rate = higher_rate > sent_rate ? higher_rate : sent_rate;
	long margin = configuration->busiest_channel_margin;
	return margin + higher_rate;
}

// After a minimum wait the busiest channel can share a budget cut if its rate exceeds
// this channel's by the configured margin. If the busiest channel has a simulation
// callback, this channel must have one too.
// @retail 0x79a10
void network_observer_reduce_busiest_channel(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long elapsed = NONE;
	long last = observer->busiest_reduction_time;
	if (last != NONE)
		elapsed = observer_time_get() - last;
	if (elapsed == NONE || elapsed >= observer->configuration->shared_reduction_wait_time)
	{
		bool has_callback = channel->has_callback;
		long selected = NONE;
		long maximum = observer_channel_rate_plus_margin(channel, observer->configuration);
		bool selected_callback = has_callback;
		for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
		{
			s_observer_bandwidth_channel *candidate = (s_observer_bandwidth_channel *)&observer->channels[i];
			if (candidate->state && candidate->active)
			{
				long rate = candidate->measured_received_rate > candidate->measured_sent_rate ? candidate->measured_received_rate : candidate->measured_sent_rate;
				if (rate > maximum)
				{
					selected_callback = candidate->has_callback;
					selected = i;
					maximum = rate;
				}
			}
		}
		if (selected != NONE && (!selected_callback || has_callback))
		{
			observer->channel_reduce_bandwidth(selected, false);
			observer->busiest_reduction_time = observer_time_get();
		}
	}
}

void network_observer_channel_set_rate(s_network_observer *observer, long index, long budget, long burst, real rate);
void network_observer_channel_reset_probe(s_network_observer *observer, long index);
void network_observer_channel_undo_probe(s_network_observer *observer, long index);

static __forceinline long observer_round(real value)
{
	return real_to_long(value);
}

// Packet loss temporarily lowers the send limits. Repeated losses can also reduce the
// budget that the channel regains when the backoff ends.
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
	if (budget <= minimum_budget) budget = minimum_budget;
	if (burst <= minimum_burst) burst = minimum_burst;
	real rate = network_observer_rate_for_size(observer, budget, channel->has_callback, channel->callback_inactive);
	long delay = channel->baseline_delay;
	// The burst limit allows one extra packet interval beyond the baseline round trip.
	long intervals = real_truncate(delay * rate * 0.001f) + 1;
	long burst_intervals = intervals + 1;
	long bytes_per_interval = delay * budget / (intervals * k_bytes_per_millisecond);
	long const &kept = bytes_per_interval;
	long limited_burst = burst_intervals * kept;
	long burst_floor = observer->configuration->minimum_burst_bytes;
	long limit = limited_burst > burst_floor ? limited_burst : burst_floor;
	if (burst > limit) burst = limit;
	network_observer_channel_set_rate(observer, index, budget, burst, rate);
	channel->loss_penalty += observer->configuration->loss_penalty_increment;
	if (channel->loss_penalty >= observer->configuration->loss_penalty_threshold)
	{
		observer->channel_reduce_bandwidth(index, false);
		channel->loss_penalty = 0;
	}
}

// Each bit tracks one packet, with the newest loss in bit zero. Reaching the loss
// threshold starts a backoff and clears the window.
// @retail 0x797b0
void network_observer_channel_record_outcome(s_network_observer *observer, long index, bool received)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	dword oldest = 1 << (observer->configuration->loss_window_count - 1);
	if (channel->loss_window & oldest) channel->loss_count--;
	channel->loss_window = (channel->loss_window & ~oldest) << 1;
	if (!received)
	{
		channel->loss_window |= 1;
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

// A new channel starts with a share of the estimated bandwidth. If the requested budgets
// exceed the limit, the observer makes room by scaling the other channels' budgets and
// burst sizes in proportion to their current shares.
// @retail 0x78e60
void network_observer_channel_start_bandwidth(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long total = 0;
	long count = 0;
	s_link_connection *connection = link_connection_get(channel->connection_index);
	for (short i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		s_observer_bandwidth_channel *other = (s_observer_bandwidth_channel *)&observer->channels[i];
		if (other->state && other->active)
		{
			count++;
			total += other->budget;
		}
	}
	// How much all channels may send together, by what the network measured or guessed.
	long budget = observer->configuration->initial_channel_budget;
	long requested = budget + total;
	long limit;
	if (observer->estimate_is_reliable[0])
	{
		long available = observer->estimated_bandwidth * 3 / 4;
		long cap = *(long *)((byte *)observer->configuration + offsetof(s_network_observer_configuration, measured_budget_cap));
		limit = available > cap ? cap : available;
	}
	else
	{
		long available = observer->estimated_bandwidth / 2;
		long cap = *(long *)((byte *)observer->configuration + offsetof(s_network_observer_configuration, unmeasured_budget_cap));
		limit = available > cap ? cap : available;
	}
	long last = observer->bandwidth_reset_time;
	if (observer_time_get() - last <= observer->configuration->startup_window_time)
	{
		long initial = (count + 1) * observer->configuration->startup_channel_floor;
		if (limit <= initial) limit = initial;
	}
	// Too much is asked for: the others give up a part of theirs.
	if (requested > limit)
	{
		long pool = total > limit ? total : limit;
		budget = pool / (count + 1);
		long floor = observer->configuration->minimum_channel_budget;
		if (budget <= floor) budget = floor;
		if (count > 0 && (real)total > 0.0f)
		{
			real scale = (real)(pool - budget) / (real)total;
			for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
			{
				s_observer_bandwidth_channel *other = (s_observer_bandwidth_channel *)&observer->channels[i];
				if (other->state && other->active)
				{
					long reduced = observer_round(other->budget * scale);
					long burst = observer_round(other->burst * scale);
					long minimum = observer->configuration->minimum_channel_budget;
					long minimum_burst = observer->configuration->minimum_burst_bytes;
					if (reduced <= minimum) reduced = minimum;
					if (burst <= minimum_burst) burst = minimum_burst;
					// Reduced rates use the new channel's old callback flags.
					real rate = network_observer_rate_for_size(observer, reduced, channel->has_callback, channel->callback_inactive);
					network_observer_channel_set_rate(observer, i, reduced, burst, rate);
				}
			}
		}
	}
	// The channel starts to measure and to adjust its limits.
	memset(&channel->active, 0, offsetof(s_network_observer_channel, message_mask) - offsetof(s_network_observer_channel, active));
	channel->active = true;
	channel->wanted = false;
	channel->has_callback = connection->callback != NULL;
	channel->callback_active = connection->callback && connection->callback->active;
	channel->callback_inactive = connection->callback && !connection->callback->active;
	channel->probe_reset_time = NONE;
	channel->sample_time = NONE;
	channel->probe_time = NONE;
	channel->probe_state = _network_observer_probe_idle;
	long delay = 0;
	if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_acknowledgement_stream_flag))
		delay = ((c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index))->m_round_trip_average;
	channel->baseline_delay = delay;
	long minimum_delay = observer->configuration->initial_delay_floor_time;
	if (delay > minimum_delay) minimum_delay = delay;
	channel->baseline_delay = minimum_delay;
	channel->probe_failures = 0;
	channel->smoothed_delay = minimum_delay;
	channel->smoothed_interval = 0;
	real rate = network_observer_rate_for_size(observer, budget, channel->has_callback, channel->callback_inactive);
	// The burst calculation uses the same interval rounding as network_observer_channel_back_off.
	long intervals = real_truncate(minimum_delay * rate * 0.001f) + 1;
	long quotient = minimum_delay * budget / (intervals * k_bytes_per_millisecond);
	// The reference and separate burst limit match the original's code.
	long const &kept = quotient;
	long burst = (intervals + 1) * kept;
	long minimum_burst = observer->configuration->minimum_burst_bytes;
	long clamped_burst = burst > minimum_burst ? burst : minimum_burst;
	real frame_rate = network_frame_rate();
	bool limited = packet_rate_is_below_limits(frame_rate, rate, observer, channel->wanted, channel->has_callback, channel->callback_inactive);
	channel->budget = budget;
	channel->rate = rate;
	channel->rate_limited = limited;
	channel->burst = clamped_burst;
}

// The conversion uses the processor's current rounding mode.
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

// A reduction cancels the channel's probe and cuts its budget by a capped fraction.
// With pass_on set, the busiest channel may also take a cut. During backoff the saved
// limits fall too, so recovery cannot restore the old budget.
// @retail 0x79c00
void s_network_observer::channel_reduce_bandwidth(long index, bool pass_on)
{
	s_network_observer *observer = this;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	if (pass_on)
		network_observer_reduce_busiest_channel(observer, index);
	if (channel->probe_pending)
		network_observer_channel_undo_probe(observer, index);
	channel->probe_failures = 0;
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
	real rate = network_observer_rate_for_size(observer, budget, channel->has_callback, channel->callback_inactive);
	if (channel->backoff)
	{
		long limited_budget = budget;
		if (channel->budget <= limited_budget)
			limited_budget = channel->budget;
		long limited_burst = channel->burst > burst ? burst : channel->burst;
		real limited_rate = channel->rate > rate ? rate : channel->rate;
		network_observer_channel_set_rate(observer, index, limited_budget, limited_burst, (real)(long)limited_rate);
		channel->backoff_budget = budget;
		channel->backoff_burst = burst;
		channel->backoff_rate = rate;
	}
	else
		network_observer_channel_set_rate(observer, index, budget, burst, rate);
	observer->cycle_reset_pending = true;
	observer->undo_probes_pending = true;
	if (pass_on)
		observer->should_sample_ceiling = true;
	network_observer_channel_reset_probe(observer, index);
}

// At the configured failure interval the observer cuts the budget and resets the count.
// If the count reaches the baseline threshold first, each failure raises the baseline delay instead.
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
	_probe_result_success,          /* the other machine received more, at an acceptable delay */
	_probe_result_undo,
	_probe_result_reduce            /* the delay grew so much that the budget must fall */
};

// Judges a trial. Repeated failures against the baseline delay can also cut the budget.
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
		bool acceptable = observer->channels[index].smoothed_delay - observer->channels[index].smoothed_interval <= observer->channels[index].baseline_delay + tolerance;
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

// Acknowledged bytes give the peer's receive rate in bits per second for this cycle.
// @retail 0x79560
long network_observer_channel_get_received_rate(s_network_observer *observer, long index)
{
	long result = 0;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (elapsed > 0)
		result = channel->received_bytes * k_bytes_per_millisecond / elapsed;
	return result;
}

// The send rate counts all bits sent per second this cycle, including unacknowledged packets.
// @retail 0x795b0
long network_observer_channel_get_sent_rate(s_network_observer *observer, long index)
{
	long result = 0;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (elapsed > 0)
		result = channel->sent_bytes * k_bytes_per_millisecond / elapsed;
	return result;
}

// A probe tries to raise the burst limit first, then the budget, then the packet rate.
// A false return can mean the trial has to wait. The observer sets exhausted_out to true
// only when none of the three limits can increase.
// @retail 0x79de0
bool network_observer_channel_start_probe(s_network_observer *observer, long index, bool *exhausted_out)
{
	long budget_limit = 0;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	bool exhausted = false;
	bool changed = false;
	// How far each of the three limits could go up.
	long increase = observer_round(channel->budget * observer->configuration->probe_growth_fraction);
	long minimum_step = observer->configuration->maximum_probe_increment;
	long step = increase <= minimum_step ? increase : minimum_step;
	long cap = observer->configuration->maximum_probe_budget;
	budget_limit = channel->budget + step;
	if (budget_limit > cap) budget_limit = cap;
	bool can_raise_budget = budget_limit > channel->budget;
	real amount;
	if (channel->rate > 0.0f) amount = (real)channel->budget / (channel->rate * 8.0f);
	else amount = 0.0f;
	long burst_limit = channel->burst + (long)amount;
	bool can_raise_burst = burst_limit > channel->burst;
	real rate_limit = network_observer_rate_above(observer, channel->rate, channel->callback_inactive);
	bool can_raise_rate = rate_limit - channel->rate > 0.0001f;
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (!can_raise_budget && !can_raise_burst && !can_raise_rate)
		exhausted = true;
	else if (elapsed >= observer->configuration->probe_readiness_time)
	{
		if (observer->probe_count >= observer->probe_limit)
		{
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
			// Raise the first limit that held traffic back in the last cycle.
			if (can_raise_burst && channel->burst_limited)
			{
				burst = burst_limit;
				changed = true;
			}
			else if (can_raise_budget && channel->budget_limited)
			{
				budget = budget_limit;
				changed = true;
			}
			else if (can_raise_rate && channel->rate_limited)
			{
				rate = rate_limit;
				changed = true;
			}
			// The others must not hold the raised one back.
			if (rate > channel->rate)
			{
				real required = (real)network_observer_scaled_size(observer, channel->has_callback, rate);
				real current = (real)budget;
				budget = (long)(current > required ? current : required);
			}
			if (budget > channel->budget)
			{
				long scaled = channel->burst * budget / channel->budget;
				if (burst <= scaled) burst = scaled;
			}
			// Start the trial, and keep the old limits in case it fails.
			if (changed)
			{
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
				long active = observer->probe_count;
				observer->cycle_reset_pending = true;
				observer->probe_count = active + 1;
			}
			channel->probe_time = observer_time_get();
		}
	}
	*exhausted_out = exhausted;
	return changed;
}

// Leaving a probe starts the waiting period before this channel can try again.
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

// Active channels report round-trip delay in milliseconds, packets per second,
// bits delivered per second and the percentage of packets lost in the sample window.
// @retail 0x78a10
bool network_observer_channel_get_quality(long index, s_network_observer *observer, long *delay, real *rate, long *received_rate, long *loss_percent)
{
	bool result = false;
	if (index >= 0 && index < MAXIMUM_OBSERVER_CHANNELS)
	{
		s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
		if (channel->state && channel->active)
		{
			*delay = channel->smoothed_delay;
			*rate = channel->rate;
			*received_rate = channel->measured_received_rate;
			*loss_percent = (long)((real)channel->sample_losses / (real)channel->sample_count * 100.0f);
			result = true;
		}
	}
	return result;
}

// The budget is in bits per second, the burst limit in bytes and the rate in packets per second.
// A rate below the channel's target makes it eligible for a faster rate on a later probe.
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

// Among channels ready to probe, a longer wait raises priority and a larger budget lowers it.
// A channel that has never tried a probe gets the full wait bonus.
// @retail 0x7a2a0
real network_observer_channel_get_probe_priority(s_network_observer *observer, long index)
{
	real result = 0.0f;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	if (channel->probe_state == _network_observer_probe_ready)
	{
		if (channel->probe_time != NONE)
		{
			long last = channel->probe_time;
			result = (real)((observer_time_get() - last) * observer->configuration->probe_priority_gain);
			if (result > observer->configuration->maximum_probe_priority)
				result = observer->configuration->maximum_probe_priority;
		}
		else
			result = observer->configuration->maximum_probe_priority;
		result -= (real)channel->budget * observer->configuration->probe_budget_penalty;
	}
	return result;
}

// Rolling back restores all three limits and leaves the channel ready for another trial.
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

// A channel that stays constrained long enough moves from idle to ready.
// The next trial must improve delivery without excessive delay to succeed.
// A cycle without a constraint ends probing.
// @retail 0x7a330
void network_observer_channel_update_probe(s_network_observer *observer, long index)
{
	if (observer->channels[index].probe_state == _network_observer_probe_idle)
	{
		long elapsed = 0;
		long last = observer->channels[index].probe_reset_time;
		if (last != NONE) elapsed = observer_time_get() - last;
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
		switch (network_observer_channel_judge_probe(observer, index))
		{
		case _probe_result_success:
			observer->channels[index].probe_state = _network_observer_probe_succeeded;
			break;
		case _probe_result_undo:
			network_observer_channel_undo_probe(observer, index);
			break;
		default:
			observer->channel_reduce_bandwidth(index, true);
			break;
		}
	}
	else
	{
		long tolerance;
		if (!observer->channels[index].has_callback) tolerance = observer->configuration->default_probe_tolerance_time;
		else tolerance = observer->configuration->callback_probe_tolerance_time;
		bool exhausted = false;
		if (!observer->channels[index].backoff && observer->channels[index].loss_penalty <= 0)
		{
			if (observer->channels[index].smoothed_delay - observer->channels[index].smoothed_interval > observer->channels[index].baseline_delay + tolerance)
				network_observer_channel_probe_failed(observer, index);
			else if (!network_observer_channel_start_probe(observer, index, &exhausted) && exhausted)
				network_observer_channel_reset_probe(observer, index);
		}
	}
}

// A budget, packet rate or burst limit stays recorded across cycles until a new trial starts.
// Each cycle with a recorded limit counts toward the next probe.
// A new low in round-trip delay replaces the baseline and clears the failure count.
// @retail 0x79480
void network_observer_finish_bandwidth_cycle(s_network_observer *observer)
{
	s_network_observer *const *observer_reference = &observer;
	long now = observer_time_get();
	observer_time_get();
	for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
	{
		s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&(*observer_reference)->channels[index];
		if (channel->state && channel->active)
		{
			long sent_rate = network_observer_channel_get_sent_rate(*observer_reference, index);
			network_observer_channel_get_received_rate(*observer_reference, index);
			long delay = channel->smoothed_delay;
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
			if (delay < channel->baseline_delay)
			{
				channel->baseline_delay = delay;
				channel->probe_failures = 0;
			}
			channel->received_bytes = 0;
			channel->sent_bytes = 0;
			channel->budget_limited = false;
			channel->burst_limited = false;
		}
	}
	observer->cycle_start_time = now;
}

// Each acknowledgement updates the average delay and the interval between replies.
// Backoff lasts a multiple of the larger of the current delay and the delay when it began.
// @retail 0x79660
void network_observer_channel_receive_sample(s_network_observer *observer, long index, long bytes, long delay, long stream_delay)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long interval = 0;
	channel->received_bytes += bytes;
	channel->stream_delay = stream_delay;
	long last = channel->sample_time;
	if (last != NONE)
		interval = observer_time_get() - last;
	channel->sample_time = observer_time_get();
	channel->smoothed_delay += (delay - channel->smoothed_delay) >> observer->configuration->delay_smoothing_shift;
	channel->smoothed_interval += (interval - channel->smoothed_interval) >> observer->configuration->delay_smoothing_shift;
	if (channel->backoff)
	{
		long delay = channel->smoothed_delay > channel->backoff_delay ? channel->smoothed_delay : channel->backoff_delay;
		long started = channel->backoff_time;
		if (observer_time_get() - started >= observer->configuration->backoff_delay_multiplier * delay)
		{
			network_observer_channel_set_rate(observer, index, channel->backoff_budget, channel->backoff_burst, channel->backoff_rate);
			channel->backoff = false;
		}
	}
	else if (channel->loss_penalty > 0)
		channel->loss_penalty--;
}

// A rate change can end the measurement cycle early. Only a long enough sample with
// no loss penalties contributes to the peak delivery rate. After a reduction the observer
// can also use the total send rate to update the smoothed bandwidth estimate.
// @retail 0x79260
void network_observer_update_bandwidth_cycle(s_network_observer *observer)
{
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (observer->cycle_reset_pending || elapsed >= observer->configuration->bandwidth_cycle_time)
	{
		if (observer->undo_probes_pending)
		{
			for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
			{
				s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
				if (channel->state && channel->active && (channel->probe_state == _network_observer_probe_trial || channel->probe_state == _network_observer_probe_succeeded))
					network_observer_channel_undo_probe(observer, index);
			}
		}
		else if (elapsed >= observer->configuration->rate_measurement_time)
		{
			long penalized = 0;
			long count = 0;
			long qualifying = 0;
			long total = 0;
			for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
			{
				s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
				if (channel->state && channel->active)
				{
					long sent = network_observer_channel_get_sent_rate(observer, index);
					long received = network_observer_channel_get_received_rate(observer, index);
					bool enough = !channel->budget_limited || received >= observer->configuration->qualifying_receive_rate;
					count++;
					penalized += channel->loss_penalty > 0;
					if (enough && !channel->rate_limited)
						qualifying++;
					channel->measured_sent_rate = sent;
					channel->measured_received_rate = received;
					total += received;
				}
			}
			if (penalized == 0)
				network_observer_update_bandwidth(observer, total, count, qualifying);
		}
		if (observer->should_sample_ceiling)
		{
			long sample_count = 0;
			long rate_total = 0;
			for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
			{
				s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
				if (channel->state && channel->active)
				{
					sample_count++;
					long rate = 0;
					long start = observer->cycle_start_time;
					long age = observer_time_get() - start;
					if (age > 0)
						rate = channel->sent_bytes * k_bytes_per_millisecond / age;
					rate_total += rate;
				}
			}
			if (sample_count > 0)
			{
				if (observer->smoothed_bandwidth != NONE)
					observer->smoothed_bandwidth = observer->smoothed_bandwidth +
						((rate_total - observer->smoothed_bandwidth) >> observer->configuration->bandwidth_smoothing_shift);
				else
					observer->smoothed_bandwidth = rate_total;
			}
		}
		network_observer_finish_bandwidth_cycle(observer);
	}
	observer->cycle_reset_pending = false;
	observer->undo_probes_pending = false;
	observer->should_sample_ceiling = false;
}

// The bandwidth tables allow up to 16 direct voice recipients. In a running game the
// active limit counts, outside one the passive limit.
// @retail 0x7a740
void network_observer_set_voice_capacities(s_network_observer *observer)
{
	long upper = 0;
	long lower = 0;
	bool found_lower = false;
	bool found_upper = false;
	s_network_observer *const *observer_reference = &observer;
	for (long index = MAXIMUM_PLAYERS_PER_SESSION; index > 0; index--)
	{
		if (!found_upper && (*observer_reference)->estimated_bandwidth >= g_network_configuration.voice_bandwidth_thresholds[_voice_bandwidth_active].values[index])
		{
			upper = index;
			found_upper = true;
		}
		if (!found_lower && (*observer_reference)->estimated_bandwidth >= g_network_configuration.voice_bandwidth_thresholds[_voice_bandwidth_passive].values[index])
		{
			lower = index;
			found_lower = true;
		}
	}
	if (g_voice_globals.initialized)
	{
		g_voice_globals.active_recipient_limit = upper;
		g_voice_globals.passive_recipient_limit = lower;
	}
}

// On the machine that runs the simulation, and on others under congestion, voice goes through a relay.
// If that machine has a channel that backs off, voice without a relay also reaches one member only.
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
		restriction = 1 + (backoff != false);  // by relay, or by relay or to one
	else if (g_network_configuration.can_restrict_voice_routing && (backoff || limited_callback))
		restriction = _voice_routing_by_relay;
	if (g_voice_globals.initialized)
		g_voice_globals.routing_restriction = restriction;
}


#include "array_sort.h"

// The sorter moves lower priorities to the end, so the highest priority gets the first trial.
// @retail 0x78a90
bool __stdcall probe_priority_compare(long first, long second, const void *context)
{
	const real *values = (const real *)context;
	return values[first] < values[second];
}

/* The same lookups as network_session_manager_get_party and network_session_manager_get_match, written out
   as the original has them in network_observer_control_bandwidth. */
static inline bool observer_party_get(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (current->state)
		{
			*session = current;
			result = true;
		}
	}
	return result;
}

static inline bool observer_match_get(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *other = (c_network_game_session *)g_session_lifecycle_state.match_session;
		if (other->state)
		{
			*session = other;
			result = true;
		}
	}
	return result;
}

// Adding or removing a simulation callback or changing its active flag restarts measurement.
// The observer checks for excessive delay every update, but only starts new probes
// at the configured interval and in priority order.
// @retail 0x78ac0
void network_observer_control_bandwidth(s_network_observer *observer)
{
	byte enabled = observer->bandwidth_control_enabled;
	// Start and stop the measurement of each channel as its connection comes, goes or changes its use.
	long i = 0;
	byte *channel_flag = (byte *)observer->channels + offsetof(s_network_observer_channel, active);
	for (; i < MAXIMUM_OBSERVER_CHANNELS; i++, channel_flag += sizeof(s_network_observer_channel))
	{
		s_network_observer_channel *base = (s_network_observer_channel *)(channel_flag - offsetof(s_network_observer_channel, active));
		s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)base;
		if (channel->state)
		{
			s_link_connection *connection = link_connection_get(base->connection_index);
			// The original turns both sides into a bool again before it compares them.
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
				/* Trusted channels and voice targets can use padding during a probe. */
				bool wanted = false;
				for (long owner = 0; owner < MAXIMUM_OBSERVER_OWNERS; owner++)
				{
					if ((base->owner_mask & (1 << owner)) && observer->owners[owner].active->channel_is_trusted(i))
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
					case _network_session_kind_party: found = observer_party_get(&session); break;
					case _network_session_kind_match: found = observer_match_get(&session); break;
					}
				}
				if (found)
				{
					long member = session->find_member_by_channel(i);
					if (member != NONE && voice_member_is_route_target(member)) wanted = true;
				}
				if (wanted != channel->wanted) channel->wanted = wanted;
			}
		}
	}
	// End a trial at once if the delay grows too much.
	i = 0;
	channel_flag = (byte *)observer->channels + offsetof(s_network_observer_channel, probe_pending);
	for (; i < MAXIMUM_OBSERVER_CHANNELS; i++, channel_flag += sizeof(s_network_observer_channel))
	{
		s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)(channel_flag - offsetof(s_network_observer_channel, probe_pending));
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
	// Now and then let the channels try higher limits, those that have waited longest first.
	long last = observer->probe_update_time;
	if (observer_time_get() - last >= observer->configuration->probe_round_time)
	{
		real values[MAXIMUM_OBSERVER_CHANNELS];
		long indices[MAXIMUM_OBSERVER_CHANNELS];
		long count = 0;
		memset(values, 0, sizeof(values));
		observer->probe_count = 0;
		for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
		{
			s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[i];
			if (channel->state && channel->active)
			{
				indices[count++] = i;
				values[i] = network_observer_channel_get_probe_priority(observer, i);
			}
		}
		/* The number of active channels sets the limit on new probes in this round. */
		long limit = observer_round(count * observer->configuration->probe_channel_fraction);
		// The original stores the limit before and after it is bounded.
		observer->probe_limit = limit;
		if (limit < 1) limit = 1;
		else if (limit > observer->configuration->maximum_probe_count)
			limit = observer->configuration->maximum_probe_count;
		observer->probe_limit = limit;
		{
			c_array_sorter sorter;
			sorter.sort_4byte(indices, count, probe_priority_compare, values);
		}
		for (long i = 0; i < count; i++) network_observer_channel_update_probe(observer, indices[i]);
		network_observer_update_bandwidth_cycle(observer);
		/* A successful trial keeps its new limits and can compete for another probe. */
		byte *probe_state_cursor = (byte *)observer->channels + offsetof(s_network_observer_channel, probe_state);
		long channels_left = MAXIMUM_OBSERVER_CHANNELS;
		do
		{
			s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)(probe_state_cursor - offsetof(s_network_observer_channel, probe_state));
			if (channel->state && channel->active && channel->probe_state == _network_observer_probe_succeeded)
			{
				channel->probe_state = _network_observer_probe_ready;
				channel->probe_failures = 0;
			}
			probe_state_cursor += sizeof(s_network_observer_channel);
		} while (--channels_left);
		observer->probe_update_time = observer_time_get();
	}
	network_observer_update_bandwidth_cycle(observer);
}

// @retail 0x81440
s_network_observer::s_network_observer()
{
	packet_link = 0;
	protocol_registry = 0;
	memset(owners, 0, sizeof(owners));
}

// The shared budget uses the callback payload size. As in network_observer_rate_for_size,
// an inactive callback limits the rate to one packet every two frames.
static __forceinline real observer_budget_rate(s_network_observer *observer, long size, bool limit)
{
	real frame_rate = network_frame_rate();
	long count = observer->configuration->callback_payload_bytes;
	real ratio = (real)size / (real)(count * 8 + k_packet_overhead_bytes * 8);
	long rate_count = observer->configuration->packet_rate_count;
	real result = 0.0f;
	for (long i = 0; i < rate_count - 1; i++)
	{
		real rate = observer->configuration->rates[i] * frame_rate;
		if (ratio >= rate)
		{
			result = rate;
			break;
		}
	}
	if (result == 0.0f)
		result = observer->configuration->rates[rate_count - 1] * frame_rate;
	if (limit)
	{
		real maximum = frame_rate * 0.5f;
		if (result > maximum)
			result = maximum;
	}
	return result;
}

/* A field of a channel, found from the place of another field at which the original's pointer stands. */
#define CHANNEL_FIELD(type, pointer, stands_at, field) (*(type *)((pointer) + \
	((long)offsetof(s_network_observer_channel, field) - (long)offsetof(s_network_observer_channel, stands_at))))

// Each update clears the old limits on every channel. Only established channels with
// a simulation callback get a share of the new budget.
static __forceinline long network_observer_list_budget_channels(s_network_observer *observer, long *indices, long channel_count)
{
	long listed_count = 0;
	byte *base_rate = (byte *)&observer->channels[0] + offsetof(s_network_observer_channel, shared_rate);
	for (long index = 0; index < channel_count; index++, base_rate += sizeof(s_network_observer_channel))
	{
		CHANNEL_FIELD(long, base_rate, shared_rate, shared_budget) = NONE;
		CHANNEL_FIELD(real, base_rate, shared_rate, shared_rate) = -1.0f;
		CHANNEL_FIELD(long, base_rate, shared_rate, shared_burst) = NONE;
		if (CHANNEL_FIELD(long, base_rate, shared_rate, state) == _network_observer_channel_state_established &&
			CHANNEL_FIELD(long, base_rate, shared_rate, connection_index) != NONE &&
			link_connection_get(CHANNEL_FIELD(long, base_rate, shared_rate, connection_index))->callback)
			indices[listed_count++] = index;
	}
	return listed_count;
}

static __forceinline long network_statistics_get_kilobits(s_network_statistics *statistics)
{
    real rate = (real)statistics->total.bytes * statistics->rate_scale;
    rate *= 8.0f;
    rate *= 1.0f / 1024.0f;
    return observer_round(rate);
}

// Sustained congestion lowers the shared send budget. After enough clear updates the
// budget can rise toward the ceiling. Each eligible channel gets an equal share, with
// a lower packet rate cap for an inactive simulation callback.
// @retail 0x779f0
void network_observer_update_channel_budgets(s_network_observer *observer)
{
	if (observer_time_since(observer->budget_update_time) >= observer->configuration->budget_update_time)
	{
		bool congested = false;
		if (observer->bandwidth_control_enabled)
		{
			long count = 0;
			long losses = 0;
			/* Windows longer than the limit are skipped. Lost packets count as late. */
			byte *sample_span = (byte *)&observer->channels[0] + offsetof(s_network_observer_channel, congestion_samples.elapsed);
			for (long channels_left = MAXIMUM_OBSERVER_CHANNELS; channels_left > 0; channels_left--, sample_span += sizeof(s_network_observer_channel))
			{
				if (CHANNEL_FIELD(long, sample_span, congestion_samples.elapsed, state) == _network_observer_channel_state_established &&
					*(long *)sample_span <= observer->configuration->maximum_sample_span_time)
				{
					count++;
					if ((real)CHANNEL_FIELD(long, sample_span, congestion_samples.elapsed, congestion_samples.total) /
						(real)CHANNEL_FIELD(long, sample_span, congestion_samples.elapsed, congestion_samples.count) >=
						observer->configuration->late_message_fraction)
						losses++;
				}
			}
			if (count > 0 && (real)losses / (real)count >= observer->configuration->congested_channel_fraction)
				congested = true;
		}
		// Count how long the network has been congested, or clear.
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
		// Lower the common budget after a while of congestion and raise it after a while without.
		if (*(volatile byte *)&observer->bandwidth_control_enabled)
		{
			s_network_statistics *statistics = &observer->statistics_sent;
			network_statistics_update(statistics);
			long rate = network_statistics_get_kilobits(statistics);
			if (observer->congested_tick_count >= observer->configuration->congested_check_count)
			{
				if (observer_time_since(observer->budget_reduction_time) >= observer->configuration->budget_reduction_wait_time)
				{
					long budget = observer->budget_floor;
					long reduced = rate - observer->configuration->congestion_reduction_step;
					long minimum = observer->configuration->minimum_shared_budget;
					if (budget > reduced) budget = reduced;
					budget = budget > minimum ? budget : minimum;
					observer->budget_floor = budget;
					observer->total_budget = budget;
					observer->budget_ceiling = observer->budget_ceiling > rate ? rate : observer->budget_ceiling;
					observer->budget_reduction_time = observer_time_get();
				}
			}
			else if (observer->clear_tick_count >= observer->configuration->uncongested_check_count)
			{
				if (rate > observer->budget_floor) observer->budget_floor = rate;
				// The original adds up in the variable itself in both branches, which the reference keeps.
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
		// Share the budget among the channels that the simulation uses.
		long indices[MAXIMUM_OBSERVER_CHANNELS];
		long count = network_observer_list_budget_channels(observer, indices, MAXIMUM_OBSERVER_CHANNELS);
		if (count > 0)
		{
			observer->budget_channel_count = count;
			if (*(volatile byte *)&observer->bandwidth_control_enabled)
			{
				observer->channel_budget = (observer->total_budget << 10) / count;
				observer->active_channel_rate = observer_budget_rate(observer, observer->channel_budget, false);
				observer->inactive_channel_rate = observer_budget_rate(observer, observer->channel_budget, true);
				observer->is_rate_limited = packet_rate_is_below_limits(network_frame_rate(), observer->active_channel_rate, observer, true, true, false);
			}
			else
			{
				observer->channel_budget = NONE;
				observer->active_channel_rate = -1.0f;
				observer->inactive_channel_rate = -1.0f;
				observer->is_rate_limited = false;
			}
		}
		for (long j = 0; j < count; j++)
		{
			s_network_observer_channel *channel = &observer->channels[indices[j]];
			s_link_connection *connection = link_connection_get(channel->connection_index);
			*(long *)((byte *)channel + offsetof(s_network_observer_channel, shared_budget)) = observer->channel_budget;
			*(real *)((byte *)channel + offsetof(s_network_observer_channel, shared_rate)) = connection->callback && connection->callback->active ?
				observer->active_channel_rate : observer->inactive_channel_rate;
			long budget = *(long *)((byte *)channel + offsetof(s_network_observer_channel, shared_budget));
			if (budget >= 0)
			{
				long delay = 0;
				if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_acknowledgement_stream_flag))
					delay = ((c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index))->m_round_trip_average;
				long interval = 0;
				if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_acknowledgement_stream_flag))
					interval = ((c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index))->m_round_trip_deviation;
				/* The burst covers the average round trip plus twice its deviation. */
				long burst = (delay + 2 * interval) * budget / k_bytes_per_millisecond;
				long minimum = observer->configuration->minimum_burst_bytes;
				*(long *)((byte *)channel + offsetof(s_network_observer_channel, shared_burst)) = burst > minimum ? burst : minimum;
			}
			else *(long *)((byte *)channel + offsetof(s_network_observer_channel, shared_burst)) = NONE;
		}
		observer->budget_update_time = observer_time_get();
	}
}

// Before the network frees its connection pool, the observer releases the connections
// and keeps the channels so network_observer_recreate_connections can reconnect them.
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

// Address lookup, the first handshake and reconnection have separate retry schedules
// in milliseconds. When a schedule runs out, the channel closes until the retry delay
// expires or an owner requests the channel again.
// @retail 0x776a0
void s_network_observer::channel_advance_connection(long channel_index)
{
	s_network_observer *observer = this;
	long const *index_reference = &channel_index;
	s_network_observer_channel *channel = &observer->channels[*index_reference];
	if (!channel->state || channel->connection_index == NONE) return;
	s_link_connection *connection = link_connection_get(channel->connection_index);
	// A closed channel starts again after a time.
	if (channel->state == _network_observer_channel_state_closed)
	{
		long started = channel->time;
		if (observer_time_get() - started >= observer->configuration->closed_channel_retry_time)
		{
			network_observer_set_channel_state(observer, _network_observer_channel_state_find_address, channel_index);
			channel->attempts = 0;
			channel->owner_flags = 0;
			channel->owner_index = NONE;
			network_observer_channel_forget_address(observer, channel_index, false, _link_connection_close_reason_none);
			network_observer_channel_check_connect(observer, channel_index);
			network_observer_update_connection(observer, channel_index);
			observer->channel_advance_connection(channel_index);
		}
	}
	// With an address, the handshake waits until a session wants the connection.
	if (channel->state == _network_observer_channel_state_address_ready && (channel->flags & _network_observer_channel_requested_flag))
	{
		network_observer_set_channel_state(observer, _network_observer_channel_state_connect_wait, channel_index);
		channel->attempts = 0;
	}
	// The three waiting states end when their delay has passed, or give up after the last attempt.
	if (channel->state == _network_observer_channel_state_find_address || channel->state == _network_observer_channel_state_connect_wait ||
		channel->state == _network_observer_channel_state_reconnect_wait)
	{
		bool wanted = false;
		long count;
		long *delays;
		if (channel->state == _network_observer_channel_state_find_address)
		{
			count = observer->configuration->address_attempt_count;
			delays = observer->configuration->address_delays;
		}
		else if (!(channel->flags & _network_observer_channel_was_connected_flag))
		{
			count = observer->configuration->connect_attempt_count;
			delays = observer->configuration->connect_delays;
		}
		else
		{
			count = observer->configuration->reconnect_attempt_count;
			delays = observer->configuration->reconnect_delays;
		}
		if (channel->attempts || (channel->flags & _network_observer_channel_was_connected_flag))
		{
			// Retries need a willing owner, as does the first attempt after a disconnect.
			for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
				if ((channel->owner_mask & (1 << i)) &&
					// the was-connected flag as a bool
					observer->owners[i].active->channel_may_send(channel_index, (channel->flags >> 2) & 1))
					wanted = true;
			if (!wanted)
			{
				if (network_observer_channel_stalled(observer, channel_index, _link_connection_close_reason_none))
				{
					network_observer_channel_forget_address(observer, channel_index, false, _link_connection_close_reason_none);
					network_observer_set_channel_state(observer, _network_observer_channel_state_closed, channel_index);
				}
				return;
			}
		}
		short const &attempts = channel->attempts;
		channel->idle_start_time = 0;
		channel->blocked_start_time = 0;
		bool due;
		if (attempts >= 0 && attempts < count)
		{
			long delay = delays[attempts];
			due = network_clock_elapsed(channel->time) >= delay;
		}
		else
		{
			network_observer_channel_forget_address(observer, channel_index, false, _link_connection_close_reason_none);
			network_observer_set_channel_state(observer, _network_observer_channel_state_closed, channel_index);
			due = false;
		}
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
				s_network_address_and_port *const &kept = address;
				link_connection_connect(kept, connection, true);
				if (channel->state == _network_observer_channel_state_connect_wait)
					network_observer_set_channel_state(observer, _network_observer_channel_state_connecting, channel_index);
				else
					network_observer_set_channel_state(observer, _network_observer_channel_state_reconnecting, channel_index);
			}
		}
	}
}

bool transport_security_resolve_address(const s_network_address_and_port *address, long local, long *index_out, XNKID *kid_out, XNKEY *key_out, XNADDR *xnaddr_out);

static __forceinline bool transport_address_is_own_machine(const s_network_address_and_port *address)
{
	if (address->address_length == k_ipv4_address_length)
		return address->ipv4_address == k_ipv4_loopback_address;
	return false;
}

// An incoming handshake needs a channel with an owner for the remote machine.
// The reply is a refusal with the sequence number of the request, or comes from the connection itself.
// @retail 0x785d0
void __stdcall network_observer_answer_connect_request(void *observer_pointer, s_network_address_and_port const *address, void const *message)
{
	// The original keeps the session ID and the refusal in the same place on its stack.
	union { XNKID session_id; long refusal_message[2]; } outcome;
	s_network_observer *observer = (s_network_observer *)observer_pointer;
	const long *request = (const long *)message;
	long failure;
	if (transport_security_get_connect_status(address) != _transport_connect_status_connected)
	{
		failure = _connect_refusal_address_not_ready;
		goto send_refusal;
	}
	{
		if (transport_address_is_own_machine(address))
			goto invalid_request;
		dword flags = request[1];
		if (flags & _link_connection_loopback_flags)
			goto invalid_request;
		// This end sees the flags of the two ends exchanged.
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
			failure = _connect_refusal_invalid_request;
			goto send_refusal;
		}
		long key_index;
		XNKEY key;
		XNADDR remote;
		if (transport_security_resolve_address(address, false, &key_index, &outcome.session_id, &key, &remote))
		{
			for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
			{
				s_network_observer_channel *channel = &observer->channels[index];
				if (channel->state && !memcmp(&remote, channel->remote_id, sizeof(remote)) && channel->owner_mask)
				{
					s_link_connection *connection = link_connection_get(channel->connection_index);
					s_network_address_and_port previous;
					link_connection_get_address(connection, &previous);
					// The new handshake takes the place of the old connection.
					dword sequence_delta = request[0] - connection->remote_sequence;
					if (connection->state > _link_connection_state_closed)
					{
						if (!transport_address_is_equal(&previous, address, false))
						{
							XNKID old_id;
							XNADDR old_remote;
							long old_key_index;
							transport_security_resolve_address(&previous, false, &old_key_index, &old_id, NULL, &old_remote);
							transport_security_get_connect_status(&previous);
							link_connection_close(connection, _link_connection_close_reason_replaced);
						}
						else if (connection->remote_sequence != NONE && sequence_delta > 0)
							link_connection_close(connection, _link_connection_close_reason_replaced);
					}
					if (connection->state <= _link_connection_state_closed)
					{
						transport_security_connect(address);
						channel->address = *address;
						channel->key_index = key_index;
						channel->id = *(s_session_id *)&outcome.session_id;
						channel->key = key;
						channel->owner_index = NONE;
						link_connection_connect(address, connection, false);
						network_observer_set_channel_state(observer, _network_observer_channel_state_connecting, index);
						channel->attempts = 0;
						network_observer_update_connection(observer, index);
					}
					link_connection_establish(connection, request[0]);
					network_observer_channel_check_connect(observer, index);
					network_observer_update_connection(observer, index);
					return;
				}
			}
		}
	}
	failure = _connect_refusal_unknown_machine;
send_refusal:
	outcome.refusal_message[0] = request[0];
	outcome.refusal_message[1] = failure;
	network_message_of_band_queue(observer->link, (long)address, _network_message_type_connect_refuse, sizeof(outcome), outcome.refusal_message);
}

// The handshake starts once the address is ready and the configured delay has elapsed.
// @retail 0x76a40
void network_observer_request_channel(s_network_observer *observer, long index)
{
	s_network_observer_channel *channel = &observer->channels[index];
	if (channel->connection_index != NONE)
	{
		if (channel->state == _network_observer_channel_state_closed)
		{
			network_observer_set_channel_state(observer, _network_observer_channel_state_find_address, index);
			channel->attempts = 0;
		}
		channel->flags |= _network_observer_channel_requested_flag;
		network_observer_channel_check_connect(observer, index);
		network_observer_update_connection(observer, index);
		observer->channel_advance_connection(index);
	}
}

// Before the link sends this frame's packets, the observer retires unused channels,
// advances open connections and adjusts the limits for game traffic and voice.
// @retail 0x75da0
void network_observer_update(s_network_observer *observer)
{
	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		s_network_observer_channel *channel = &observer->channels[i];
		if (channel->state)
		{
			if (!channel->owner_mask && network_observer_channel_stalled(observer, i, _link_connection_close_reason_channel_unused))
				network_observer_channel_dispose(observer, i);
			if (channel->state)
			{
				network_observer_channel_check_connect(observer, i);
				network_observer_update_connection(observer, i);
				observer->channel_advance_connection(i);
				network_observer_check_channel_activity(observer, i);
				network_observer_channel_probe(observer, i);
			}
		}
	}
	network_observer_update_channel_budgets(observer);
	network_observer_control_bandwidth(observer);
	network_observer_set_voice_restriction(observer);
}

// Once the connection pool is available again, each surviving channel gets a new link
// and resumes its connection attempts with the same remote machine.
// @retail 0x78900
void network_observer_recreate_connections(s_network_observer *observer)
{
	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		s_network_observer_channel *channel = &observer->channels[i];
		if (channel->state)
		{
			XNADDR const *channel_xnaddr = (XNADDR const *)channel->remote_id;
			char name[256];
			format_title_address(channel_xnaddr, name, sizeof(name), false);
			long connection = link_connection_allocate((long)name, k_observer_connection_flags);
			channel->connection_index = connection;
			if (connection != NONE) link_connection_get(connection)->owner = (c_connection_owner *)observer;
			network_observer_channel_check_connect(observer, i);
			network_observer_update_connection(observer, i);
			observer->channel_advance_connection(i);
		}
	}
}
