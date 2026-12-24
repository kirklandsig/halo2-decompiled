// @flags /O2 /Ob1 /arch:SSE /Gr
/* SESSION_CHANNEL_OBSERVER.CPP: the network observer's owners and channels (the
   session code sends through it) */

#include "base_definitions.h"
#include "globals.h"
#include "session_channel_observer.h"
#include "slot_handler.h"
#include "network_session_records.h"
#include "network_configuration_records.h"
#include "real_math_types.h"
#include "network_voice.h"
#include "party_and_match_sessions.h"
#include <xtl.h>
#include <string.h>
#include <float.h>

struct s_session_machine_address
{
	byte data[6];
};

/* the security keys (transport_title_address_forget) and the transport */
bool transport_security_find_address(long key_index, long local, word port, const XNADDR *xnaddr, s_network_address_and_port *address);
bool transport_security_connect(const s_network_address_and_port *address);

// Returns the current time in milliseconds, or the fixed network time while that applies.
// @retail 0x75870
long network_clock_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

// Returns how many milliseconds have passed since the given time.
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

/* the sessions (g_session_channel_session_list; session_message_dispatch.cpp) */
struct s_network_session_list;
s_network_session_list *g_session_channel_session_list;
c_network_game_session *network_session_manager_find_session(s_network_session_list *manager, const s_session_id *session_id);

/* how long ago the session with this id started, or 0 */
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

/* the object a connection reports to */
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

// @retail 0x75930
bool link_connection_get_address(s_link_connection *connection, s_network_address_and_port *address)
{
	bool result = false;
	if (connection->state != 0 && connection->state != 1)
	{
		*address = connection->address;
		result = true;
	}
	return result;
}

// @retail 0x75a90
void network_observer_set_owner_key(s_network_observer *observer, long owner, long key_index, const byte *key, const s_network_session_id *id, long local)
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

// @retail 0x75d30
long network_observer_find_channel_by_machine(s_network_observer *observer, long owner, const s_session_machine_address *address)
{
	long result = NONE;
	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		if (observer->channels[i].state && (observer->channels[i].owner_mask & (1 << owner)))
		{
			s_network_observer_channel *channel = &observer->channels[i];
			s_session_machine_address machine = *(s_session_machine_address *)((byte *)channel->remote_id + 0xa);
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
		if (connection->state > 2)
			link_connection_close(connection, 0x11);
	}
}

/* the transport address of an owner's machine, from its secure key */
// @retail 0x783d0
bool network_observer_get_owner_address(s_network_observer *observer, long owner, const XNADDR *xnaddr, s_network_address_and_port *address, long *key_index, s_network_session_id *id, XNKEY *key)
{
	bool result = false;
	if (observer->owners[owner].active && observer->owners[owner].key_index != NONE)
	{
		s_network_address_and_port secure_address;
		if (transport_security_find_address(observer->owners[owner].key_index, observer->owners[owner].local, 1000, xnaddr, &secure_address) && transport_security_connect(&secure_address))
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

// @retail 0x75e80
void network_observer_send_message(s_network_observer *observer, long owner, long channel_index, bool out_of_band, long message_type, long message_size, const void *message)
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
				s_network_session_id id;
				XNKEY key;
				if (!network_observer_get_owner_address(observer, owner, (const XNADDR *)channel->remote_id, &address, &key_index, &id, &key))
					return;
			}
			network_message_of_band_queue(observer->link, (long)&address, message_type, message_size, (void *)message);
		}
		else if (connection->state > 2)
		{
			unsigned __int64 bit = (unsigned __int64)1 << message_type;
			if (channel->message_mask & bit)
				channel->message_mask &= ~bit;
			unreliable_stream_queue_message(network_stream_get(connection->stream_index), message_type, message_size, message);
		}
	}
}

// @retail 0x768b0
bool network_observer_channel_ready(s_network_observer *observer, long owner, long channel_index, long message_type)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	bool result = false;

	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state == 5)
		{
			if (!(channel->message_mask & ((unsigned __int64)1 << message_type)))
				result = link_connection_send_capacity(connection) * 4 < 0x4000;
			else
				result = link_connection_send_capacity(connection) * 4 < 0xc000;
		}
	}
	return result;
}

// @retail 0x76930
void network_observer_mark_message(s_network_observer *observer, long owner, long channel_index, long message_type)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];

	if (channel->connection_index != NONE && link_connection_get(channel->connection_index)->state == 5)
	{
		unsigned __int64 bit = (unsigned __int64)1 << message_type;
		if (!(channel->message_mask & bit))
			channel->message_mask |= bit;
	}
}

/* network_clock_now, which retail inlines here */
static inline long observer_time_get(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

// @retail 0x77330
void network_observer_set_channel_state(s_network_observer *observer, long state, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->state != state)
	{
		channel->state = state;
		channel->time = observer_time_get();
		if (channel->state == 1)
		{
			for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
			{
				if (channel->owner_mask & (1 << i))
					observer->owners[i].active->channel_closed(channel_index);
			}
		}
	}
}

// @retail 0x75c80
bool network_observer_get_bandwidth(s_network_observer *observer, long *value4e08, real *ratio, long *value4e0c)
{
	bool result = false;
	if (observer->peak_bandwidth != NONE && observer->smoothed_bandwidth != NONE)
	{
		long count = observer->constrained_period_count;
		if (observer->unconstrained_period_count + count > 0)
		{
			real fraction = (real)observer->unconstrained_period_count / (real)(observer->unconstrained_period_count + count);
			*value4e08 = observer->peak_bandwidth;
			*ratio = fraction;
			*value4e0c = observer->smoothed_bandwidth;
			result = true;
		}
	}
	return result;
}

// @retail 0x769a0
bool network_observer_channel_timed_out(s_network_observer *observer, long owner, long channel_index)
{
	s_network_observer *const *local_0 = &observer;
	s_network_observer_channel *channel = &(*local_0)->channels[channel_index];
	bool result = false;
	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state == 5)
		{
			long last = connection->timers[1].time;
			long since = observer_time_get() - last;
			long time = 0;
			if (connection->state > 2)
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

/* closes a channel's connection when nothing has come over it for too long */
// @retail 0x773a0
void network_observer_check_channel_activity(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->state)
	{
		if (channel->connection_index != NONE)
		{
			s_link_connection *connection = link_connection_get(channel->connection_index);
			if (connection->state == 5)
			{
				long last = connection->timers[0].time;
				if (observer_time_get() - last < observer->configuration->recent_send_time)
				{
					long since_activity = network_clock_elapsed(channel->activity_start_time);
					long local_0 = connection->state;
					long local_1 = 0;
					if (local_0 > 2)
						local_1 = connection->timers[3].time;
					long since_timer = network_clock_elapsed(local_1);
					if (since_activity >= observer->configuration->sustained_send_time && since_timer >= observer->configuration->receive_silence_time)
						link_connection_close(connection, 0x10);
					return;
				}
			}
		}
		channel->activity_start_time = observer_time_get();
	}
}

/* network_clock_elapsed, which retail inlines here */
static inline long observer_time_since(long time)
{
	return observer_time_get() - time;
}

long link_connection_send_capacity(s_link_connection *connection);

/* whether a channel has to be given up: its connection's send window has
   stayed full (the connection is closed for the reason) or it has had no
   connection for too long, or its address has gone */
// @retail 0x77580
bool network_observer_channel_stalled(s_network_observer *observer, long channel_index, long reason)
{
	bool local_1 = false;
	bool blocked = true;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state == 5)
		{
			if (link_connection_send_capacity(connection) < 0x4000)
				blocked = false;
			else
				link_connection_close(connection, reason);
		}
	}
	if (!channel->idle_start_time)
		channel->idle_start_time = observer_time_get();
	bool expired = observer_time_since(channel->idle_start_time) > g_network_configuration.unused_channel_wait_time;
	if (blocked)
	{
		if (!channel->blocked_start_time)
			channel->blocked_start_time = observer_time_get();
		long local_0 = observer_time_since(channel->blocked_start_time);
		if (expired || local_0 > g_network_configuration.blocked_channel_wait_time)
			{
				local_1 = true;
				goto local_2;
			}
	}
	else
	{
		channel->blocked_start_time = 0;
		if (expired)
			{
				local_1 = true;
				goto local_2;
			}
	}
	if (!transport_address_is_set(&channel->address))
		{
			local_1 = true;
			goto local_2;
		}
local_2:
	return local_1;
}
/* the security code's connect status of an address (network_session_codecs.cpp) */
long transport_security_get_connect_status(const s_network_address_and_port *address);

/* the connect status of a channel's address (0 when it has none) */
// @retail 0x78580
long network_observer_channel_connect_status(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	long result = 0;
	if (transport_address_is_set(&channel->address))
		result = transport_security_get_connect_status(&channel->address);
	return result;
}

// @retail 0x78150
long network_observer_scaled_size(s_network_observer *observer, bool flag, real scale)
{
	long count = flag ? observer->configuration->callback_payload_bytes : observer->configuration->standard_payload_bytes;
	return real_to_long((real)(count * 8 + 0x168) * scale);
}

/* the message gateway's outgoing packet (out_of_band_packets.cpp) */
struct s_network_message_gateway;
void network_message_gateway_send_pending_messages_to_address(s_network_message_gateway *gateway, s_network_address_and_port const *address);

/* forgets a channel's address: closes its connection, flushes the messages
   waiting for the address and, when asked, marks its owner */
// @retail 0x784a0
void network_observer_channel_forget_address(s_network_observer *observer, long channel_index, bool mark_owner, long reason)
{
	long const *reason_reference = &reason;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state > 2)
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
/* the quality of service probes (unknown_07b4c0.cpp) */
void qos_release(long handle);

/* closes a channel and clears it */
// @retail 0x76ef0
void network_observer_channel_dispose(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	network_observer_channel_forget_address(observer, channel_index, false, 0xe);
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

/* disposes every open channel and forgets the owners */
// @retail 0x75a40
void network_observer_dispose_channels(s_network_observer *observer)
{
	for (long channel_index = 0; channel_index < MAXIMUM_OBSERVER_CHANNELS; channel_index++)
	{
		if (observer->channels[channel_index].state != 0)
			network_observer_channel_dispose(observer, channel_index);
	}
	memset(observer->owners, 0, sizeof(observer->owners));
	observer->configuration = NULL;
	observer->protocol_registry = NULL;
	observer->packet_link = NULL;
}

/* a connecting channel whose address stopped connecting starts over */
// @retail 0x76f50
void network_observer_channel_check_connect(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	long state = channel->state;
	if (state == 0)
		return;
	if (state > 0)
	{
		if (state <= 2)
			return;
		if (state == 3)
		{
			long status = network_observer_channel_connect_status(observer, channel_index);
			if (status == 2)
			{
				network_observer_set_channel_state(observer, 4, channel_index);
			}
			else if (status != 1)
			{
				network_observer_channel_forget_address(observer, channel_index, true, 0);
				network_observer_set_channel_state(observer, 2, channel_index);
				channel->attempts++;
			}
			return;
		}
	}
	if (network_observer_channel_connect_status(observer, channel_index) != 2)
	{
		network_observer_channel_forget_address(observer, channel_index, true, 0xd);
		network_observer_set_channel_state(observer, 2, channel_index);
		channel->attempts = 0;
	}
}

/* finds an address for a channel: its current one while it connects, or the
   first of its owners' secure keys not tried yet */
// @retail 0x78330
bool network_observer_channel_find_address(s_network_observer *observer, long channel_index)
{
	volatile bool result = false;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	long status = network_observer_channel_connect_status(observer, channel_index);
	if (status > 0 && status <= 2)
		return true;
	network_observer_channel_forget_address(observer, channel_index, false, 0);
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
/* the channel that carries a connection (NONE when none does) */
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

/* retail does not use the channel it finds */
// @retail 0x76640
void s_network_observer::connection_updated(long connection_index, long value)
{
	long channel_index = network_observer_find_channel_by_connection(this, connection_index);
}
/* a packet went out on a connection */
// @retail 0x76670
void s_network_observer::packet_sent(long connection_index, long size, bool flag)
{
	long channel_index = network_observer_find_channel_by_connection(this, connection_index);
	network_statistics_add(&statistics_sent, size);
	if (channels[channel_index].active)
	{
		channels[channel_index].sent_bytes += size;
		if (flag)
			channels[channel_index].budget_limited = true;
	}
}

void network_observer_channel_receive_sample(s_network_observer *observer, long index, long bytes, long delay, long stream_delay);

// @retail 0x76720
void s_network_observer::packet_received(long connection_index, long size, long delay)
{
	long channel_index = network_observer_find_channel_by_connection(this, connection_index);
	s_network_observer_channel *channel = &channels[channel_index];
	s_link_connection *connection = link_connection_get(channel->connection_index);
	network_statistics_add(&channel->statistics_received, size);
	if (channel->active)
	{
		long stream_delay = 0;
		if (connection->state == 5 && (connection->flags & 8))
			stream_delay = *(long *)((byte *)network_reliable_stream_get(connection->reliable_stream_index) + 0x96c);
		network_observer_channel_receive_sample(this, channel_index, size, delay, stream_delay);
	}
}

void network_observer_channel_record_outcome(s_network_observer *observer, long index, bool received);
struct s_network_samples;
void network_samples_add(s_network_samples *samples, long value);

// @retail 0x76810
void s_network_observer::connection_v03(long connection_index, bool received, bool flag)
{
	long channel_index = network_observer_find_channel_by_connection(this, connection_index);
	s_network_observer_channel *channel = &channels[channel_index];
	network_samples_add((s_network_samples *)channel->loss_samples, !received);
	network_samples_add((s_network_samples *)channel->congestion_samples, flag);
	if (channel->active)
		network_observer_channel_record_outcome(this, channel_index, received);
}

bool network_session_manager_get_party(c_network_game_session **session);
bool network_session_manager_get_match(c_network_game_session **session);
bool voice_member_is_route_target(long member);
bool voice_player_has_channel(long player);
long voice_player_get_bandwidth(long player);

static inline bool observer_voice_enabled(void)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = g_voice_globals.mode != 0;
	return result;
}

// Tells whether voice goes to the channel's member, as a route target or with the bandwidth it takes.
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
		case 1:
			found = network_session_manager_get_party(&session);
			break;
		case 2:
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
			else if (voice_player_has_channel(member))
			{
				result = true;
				*bandwidth = voice_player_get_bandwidth(member);
			}
		}
	}
	return result;
}

/* whether one of a channel's owners treats it as a host or local channel,
   once its connection has been up long enough */
// @retail 0x77940
bool network_observer_channel_has_host(s_network_observer *observer, long channel_index)
{
	bool result = false;
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->connection_index != NONE)
	{
		s_link_connection *connection = link_connection_get(channel->connection_index);
		if (connection->state >= 4)
		{
			long time = 0;
			if (connection->state > 2)
				time = connection->timers[1].time;
			if (observer_time_get() - time >= observer->configuration->host_send_idle_time)
			{
				for (long owner = 0; owner < MAXIMUM_OBSERVER_OWNERS; owner++)
				{
					if ((channel->owner_mask & (1 << owner)) && observer->owners[owner].active->channel_is_host_or_local(channel_index))
					{
						result = true;
						goto local_0;
					}
				}
			}
			goto local_0;
		}
	}
local_0:
	return result;
}

/* the video refresh rate (main_frame_timing.cpp) */
extern short g_video_refresh_rate;

extern s_connection_counter g_main_time_last_frame_vblank_count;
void network_samples_reset(s_network_samples *samples);

static inline void observer_statistics_reset(s_network_statistics *statistics);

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
			switch (channel->state)
			{
			case 1: break;
			case 2: break;
			case 3: break;
			case 4: break;
			case 5: break;
			case 6:
			case 8:
				if (connection->state == 5)
					network_observer_set_channel_state(observer, 7, channel_index);
				else if (connection->state <= 2)
				{
					switch (connection->close_reason)
					{
					case 9:
						network_observer_channel_forget_address(observer, channel_index, true, 0);
						network_observer_set_channel_state(observer, 2, channel_index);
						channel->attempts = 0;
						break;
					case 1:
					case 2:
					case 5:
						network_observer_channel_forget_address(observer, channel_index, true, 15);
						network_observer_set_channel_state(observer, 1, channel_index);
						goto state_updated;
					}
					if (channel->state == 6)
					{
						network_observer_set_channel_state(observer, 5, channel_index);
						channel->attempts++;
					}
					else
					{
						network_observer_set_channel_state(observer, 9, channel_index);
						channel->attempts++;
					}
				}
				break;
			case 7:
				if (connection->state != 5)
				{
					if (connection->state > 2)
						network_observer_set_channel_state(observer, 8, channel_index);
					else
					{
						network_observer_set_channel_state(observer, 9, channel_index);
						channel->attempts = 0;
					}
				}
				break;
			case 9: break;
			default: __assume(0);
			}
		}
		else
		{
			network_observer_channel_forget_address(observer, channel_index, true, 0);
			network_observer_set_channel_state(observer, 1, channel_index);
		}
	state_updated:
		if (channel->flags & 2)
		{
			if (!connection || connection->state != 5 || connection->local_sequence != channel->local_sequence)
			{
				for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
					if (channel->owner_mask & (1 << i))
						observer->owners[i].active->channel_connection_changed(channel_index, channel->local_sequence, false);
				channel->flags &= ~2;
				channel->local_sequence = NONE;
			}
		}
		if (!(channel->flags & 2) && channel->state == 7)
		{
			channel->activity_start_time = observer_time_get();
			observer_statistics_reset(&channel->statistics_sent);
			observer_statistics_reset(&channel->statistics_received);
			network_samples_reset((s_network_samples *)channel->loss_samples);
			network_samples_reset((s_network_samples *)channel->congestion_samples);
			*(long *)((byte *)channel + 0x480) = NONE;
			*(long *)((byte *)channel + 0x488) = NONE;
			*(real *)((byte *)channel + 0x484) = -1.0f;
			*(long *)((byte *)channel + 0x470) = observer_time_get() - 1000;
			long refresh = g_video_refresh_rate;
			if (refresh <= 0) refresh = 60;
			/* the counter read as one 64-bit value (main_frame_timing.cpp's view of it) */
			*(__int64 *)((byte *)channel + 0x478) = *(__int64 *)&g_main_time_last_frame_vblank_count - refresh;
			channel->flags |= 6;
			channel->local_sequence = connection->local_sequence;
			for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
				if (channel->owner_mask & (1 << i))
					observer->owners[i].active->channel_connection_changed(channel_index, channel->local_sequence, true);
		}
	}
}

/* the game's frame rate: 25 on a 50 Hz display, otherwise 30 */
char *string_format_bounded(char *buffer, long maximum_count, const char *format, ...);
char *string_append_formatted(char *buffer, long maximum_count, const char *format, ...);
long link_connection_allocate(long unused_owner, dword flags);

static inline void observer_statistics_initialize(s_network_statistics *statistics, long interval)
{
	statistics->interval = interval;
	statistics->period = statistics->interval / NUMBER_OF_STATISTICS_SAMPLES;
	statistics->rate_scale = 1000.0f / statistics->interval;
	observer_statistics_reset(statistics);
}

/* the text form of a title address: its internet address in dotted form and,
   on request, its hardware address after it. Retail has this sequence inline
   in 0x76aa0 and 0x78900 (the copy, the swap and the unread store of the
   swapped address at both; the hardware address only in the first). The
   swap's operand order in 0x78900 follows the count of locals ahead of `ip`:
   with the hardware bytes read through a pointer here and the address named
   in 0x78900 it is retail's (both match). */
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

// @retail 0x76aa0
long network_observer_attach_channel(s_network_observer *observer, long owner_index, const XNADDR *address)
{
	long i = 0;
	s_network_observer_channel *local_0 = observer->channels;
	long result = NONE;
	for (; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		if (local_0[i].state && !memcmp(address, local_0[i].remote_id, sizeof(*address)))
		{
			result = i;
			break;
		}
	}
	if (result == NONE)
	{
		long index = NONE;
		for (long j = 0; j < MAXIMUM_OBSERVER_CHANNELS; j++)
		{
			if (!local_0[j].state)
			{
				index = j;
				break;
			}
		}
		if (index == NONE)
		{
			for (long j = 0; j < MAXIMUM_OBSERVER_CHANNELS; j++)
			{
				if (local_0[j].state && !local_0[j].owner_mask)
				{
					index = j;
					s_network_observer_channel *channel = &observer->channels[j];
					network_observer_channel_forget_address(observer, j, false, 0xe);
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
		if (index != NONE)
		{
			s_network_observer *local_1 = observer;
			s_network_observer_channel *channel = &local_1->channels[index];
			char name[256];
			format_title_address(address, name, sizeof(name), true);
			long connection_index = link_connection_allocate((long)name, 0x38);
			if (connection_index != NONE)
			{
				channel->connection_index = connection_index;
				link_connection_get(connection_index)->owner = (c_connection_owner *)local_1;
				channel->state = 2;
				channel->time = observer_time_get();
				channel->local_sequence = NONE;
				memcpy(channel->remote_id, address, sizeof(*address));
				channel->activity_start_time = observer_time_get();
				channel->idle_start_time = 0;
				channel->blocked_start_time = 0;
				observer_statistics_initialize(&channel->statistics_sent, local_1->configuration->statistics_interval);
				observer_statistics_initialize(&channel->statistics_received, local_1->configuration->statistics_interval);
				*(long *)channel->loss_samples = *(long *)((byte *)local_1->configuration + 0xfc);
				network_samples_reset((s_network_samples *)channel->loss_samples);
				*(long *)channel->congestion_samples = *(long *)((byte *)local_1->configuration + 0xfc);
				network_samples_reset((s_network_samples *)channel->congestion_samples);
				channel->attempts = 0;
				channel->owner_flags = 0;
				channel->owner_index = NONE;
				network_observer_channel_forget_address(local_1, index, false, 0);
				result = index;
			}
		}
	}
	if (result != NONE)
	{
		s_network_observer *local_1 = observer;
		s_network_observer_channel *channel = &local_1->channels[result];
		channel->owner_mask |= (byte)(1 << owner_index);
		if (channel->flags & 2)
			local_1->owners[owner_index].active->channel_connection_changed(result, channel->local_sequence, true);
	}
	return result;
}

static inline real network_frame_rate(void)
{
	long refresh = g_video_refresh_rate;
	if (refresh <= 0)
		refresh = 60;
	return refresh == 50 ? 25.0f : 30.0f;
}

/* the first of the configuration's rates (per frame) that a packet of this
   size per frame reaches, else the last one */
// @retail 0x78090
real network_observer_rate_for_size(s_network_observer *observer, long size, bool large, bool limit)
{
	real frame_rate = network_frame_rate();
	long count = large ? observer->configuration->callback_payload_bytes : observer->configuration->standard_payload_bytes;
	real ratio = (real)size / (real)(count * 8 + 0x168);
	long rate_count = observer->configuration->rate_count;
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

/* whether a rate is below the configured rate or the frame rate */
PRIVATE __forceinline bool packet_rate_is_below_limits(real arg_0, real arg_1, s_network_observer *arg_2, bool arg_3, bool arg_4, bool arg_5)
{
	bool local_0 = false;
	if (arg_3 && arg_1 + 0.0001f < arg_2->configuration->target_frame_fraction * arg_0)
		local_0 = true;
	if (arg_4)
	{
		if (arg_5)
			arg_0 *= 0.5f;
		if (arg_1 + 0.0001f < arg_0)
			local_0 = true;
	}
	return local_0;
}

// @retail 0x78190
bool network_observer_rate_below(s_network_observer *observer, real rate, bool check_configured, bool check_frame_rate, bool half)
{
	real frame_rate = network_frame_rate();
	return packet_rate_is_below_limits(frame_rate, rate, observer, check_configured, check_frame_rate, half);
}

/* the smallest of the configuration's rates (per frame) above a minimum, or
   the minimum when none is */
// @retail 0x78210
real network_observer_rate_above(s_network_observer *observer, real minimum, bool limit)
{
	real frame_rate = network_frame_rate();
	real result = FLT_MAX;
	s_network_observer_configuration *configuration = observer->configuration;
	for (long i = configuration->rate_count - 1; i >= 0; i--)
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

/* sets the observer up: its link, its configuration and its owners and
   channels cleared */
// @retail 0x75970
bool network_observer_initialize(s_network_observer *observer, void *unknown04, s_network_observer_configuration *configuration, void *unknown0c, void *link)
{
	observer->packet_link = unknown04;
	observer->protocol_registry = unknown0c;
	observer->link = link;
	observer->configuration = configuration;
	memset(observer->owners, 0, sizeof(observer->owners));
	network_statistics_initialize(&observer->statistics_sent, observer->configuration->statistics_interval);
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

/* counts the periods the traffic stayed over or under the configured share
   of the bandwidth, and tracks the largest and the smoothed value; the total
   comes before the count (network_observer_update_bandwidth_cycle loads the count first, then the total) */
// @retail 0x77f90
void network_observer_update_bandwidth(s_network_observer *observer, long value, long count, long size)
{
	if (count > 0)
	{
		bool over;
		if ((real)size > (real)count * observer->configuration->qualifying_channel_fraction)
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
	if (value > observer->peak_bandwidth)
		observer->peak_bandwidth = value;
	if (observer->smoothed_bandwidth != NONE && value > observer->smoothed_bandwidth)
		observer->smoothed_bandwidth += (value - observer->smoothed_bandwidth) >> observer->configuration->bandwidth_smoothing_shift;
}

/* clears a direction's traffic (as link_endpoints_and_routes.cpp's helper) */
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

/* starts the bandwidth estimate over */
// @retail 0x75af0
void network_observer_reset_bandwidth(s_network_observer *observer)
{
	observer->budget_floor = observer->configuration->minimum_shared_budget;
	observer->budget_ceiling = 0x400;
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
	s_network_observer_channel *local_0 = &observer->channels[0];
	long local_1 = MAXIMUM_OBSERVER_CHANNELS;
	do
	{
		if (local_0->state && local_0->active)
			local_0->active = false;
		local_0++;
	} while (--local_1);
}

/* a probe target (as unknown_07b4c0.cpp's) */
struct s_qos_target
{
	XNKID kid;
	XNKEY key;
	XNADDR xna;
};

/* src/unknown_07b4c0.cpp */
long qos_lookup(long kind, long count, long bits_per_second, s_qos_target *targets);
bool qos_is_complete(long handle);

/* probes a channel's machine once, with the first of its owners' secure
   keys, and keeps the result */
// @retail 0x77480
void network_observer_channel_probe(s_network_observer *observer, long channel_index)
{
	s_network_observer_channel *channel = &observer->channels[channel_index];
	if (channel->state && channel->qos_handle == NONE && !(channel->flags & 8))
	{
		for (long owner = 0; owner < MAXIMUM_OBSERVER_OWNERS; owner++)
		{
			if ((channel->owner_mask & (1 << owner)) && observer->owners[owner].key_index != NONE)
			{
				s_qos_target target;
				*(s_network_session_id *)&target.kid = observer->owners[owner].id;
				target.key = *(XNKEY *)observer->owners[owner].key;
				target.xna = *(XNADDR *)channel->remote_id;
				channel->qos_handle = qos_lookup(0, 1, NONE, &target);
				break;
			}
		}
	}
	long handle = channel->qos_handle;
	if (handle != NONE && qos_is_complete(handle))
	{
		s_qos_result *result = &channel->probe_metrics;
		s_qos_result *const *local_0 = &result;
		if (qos_target_result(handle, 0, *local_0))
		{
			channel->flags |= 0x10;
			channel->probe_metrics.data = NULL;
			channel->probe_metrics.data_size = 0;
		}
		qos_release(channel->qos_handle);
		channel->qos_handle = NONE;
		channel->flags |= 8;
	}
}

/* A local view of the channel's measurement and probe fields. */
struct s_observer_bandwidth_channel
{
	long state;
	byte unknown04[0xc - 4];
	long connection_index;
	byte unknown10[0x250 - 0x10];
	long sample_count;
	byte unknown254[0x358 - 0x254];
	long sample_losses;
	byte unknown35c[0x48c - 0x35c];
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



static __forceinline long observer_channel_rate_plus_margin(s_observer_bandwidth_channel *arg_0, s_network_observer_configuration *arg_1)
{
	long local_0 = arg_0->measured_sent_rate;
	long local_1 = arg_0->measured_received_rate;
	local_1 = local_1 > local_0 ? local_1 : local_0;
	long local_2 = *(long *)((byte *)arg_1 + 0x1b8);
	return local_2 + local_1;
}

// Reduces the channel with the most traffic when it is well above the given one, at most once in a while.
// @retail 0x79a10
void network_observer_reduce_busiest_channel(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long elapsed = NONE;
	long last = observer->busiest_reduction_time;
	if (last != NONE)
		elapsed = observer_time_get() - last;
	if (elapsed == NONE || elapsed >= *(long *)((byte *)observer->configuration + 0x1bc))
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

static __forceinline long real_to_long(real value);

static __forceinline long observer_round(real value)
{
	return real_to_long(value);
}

// Lowers a channel's budget, burst and rate for a time after packet losses, keeping the old values.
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
	if (channel->probe_state == 2 || channel->probe_state == 3)
		network_observer_channel_undo_probe(observer, index);
	long budget = observer_round(channel->budget * *(real *)((byte *)observer->configuration + 0x180));
	long burst = observer_round(channel->burst * *(real *)((byte *)observer->configuration + 0x180));
	long minimum_budget = *(long *)((byte *)observer->configuration + 0x14c);
	long minimum_burst = *(long *)((byte *)observer->configuration + 0xe0);
	if (budget <= minimum_budget) budget = minimum_budget;
	if (burst <= minimum_burst) burst = minimum_burst;
	real rate = network_observer_rate_for_size(observer, budget, channel->has_callback, channel->callback_inactive);
	long delay = channel->baseline_delay;
	long intervals = real_truncate(delay * rate * 0.001f) + 1;
	long local_0 = intervals + 1;
	long local_1 = delay * budget / (intervals * 8000);
	long const &kept = local_1;
	long limited_burst = local_0 * kept;
	long local_2 = *(long *)((byte *)observer->configuration + 0xe0);
	long limit = limited_burst > local_2 ? limited_burst : local_2;
	if (burst > limit) burst = limit;
	network_observer_channel_set_rate(observer, index, budget, burst, rate);
	channel->loss_penalty += *(long *)((byte *)observer->configuration + 0x184);
	if (channel->loss_penalty >= *(long *)((byte *)observer->configuration + 0x188))
	{
		observer->channel_reduce_bandwidth(index, false);
		channel->loss_penalty = 0;
	}
}

// Notes whether a packet arrived, and backs the channel off when too many of the last ones were lost.
// @retail 0x797b0
void network_observer_channel_record_outcome(s_network_observer *observer, long index, bool received)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	dword oldest = 1 << (*(long *)((byte *)observer->configuration + 0x174) - 1);
	if (channel->loss_window & oldest) channel->loss_count--;
	channel->loss_window = (channel->loss_window & ~oldest) << 1;
	if (!received)
	{
		channel->loss_window |= 1;
		channel->loss_count++;
		if ((real)channel->loss_count >=
			(real)*(long *)((byte *)observer->configuration + 0x174) * *(real *)((byte *)observer->configuration + 0x178))
		{
			network_observer_channel_back_off(observer, index);
			channel->loss_count = 0;
			channel->loss_window = 0;
		}
	}
}

// The tail is the burst limit of network_observer_channel_back_off again: the per-interval quotient read through a reference-bound local,
// and the larger of the product and the configured minimum held in its own local until the store.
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
	long budget = *(long *)((byte *)observer->configuration + 0x158);
	long requested = budget + total;
	long limit;
	if (observer->estimate_is_reliable[0])
	{
		long available = observer->estimated_bandwidth * 3 / 4;
		long cap = *(long *)((byte *)observer->configuration + 0x160);
		limit = available > cap ? cap : available;
	}
	else
	{
		long available = observer->estimated_bandwidth / 2;
		long cap = *(long *)((byte *)observer->configuration + 0x15c);
		limit = available > cap ? cap : available;
	}
	long last = observer->bandwidth_reset_time;
	if (observer_time_get() - last <= *(long *)((byte *)observer->configuration + 0x154))
	{
		long initial = (count + 1) * *(long *)((byte *)observer->configuration + 0x164);
		if (limit <= initial) limit = initial;
	}
	if (requested > limit)
	{
		long pool = total > limit ? total : limit;
		budget = pool / (count + 1);
		long floor = *(long *)((byte *)observer->configuration + 0x14c);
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
					long minimum = *(long *)((byte *)observer->configuration + 0x14c);
					long minimum_burst = *(long *)((byte *)observer->configuration + 0xe0);
					if (reduced <= minimum) reduced = minimum;
					if (burst <= minimum_burst) burst = minimum_burst;
					real rate = network_observer_rate_for_size(observer, reduced, channel->has_callback, channel->callback_inactive);
					network_observer_channel_set_rate(observer, i, reduced, burst, rate);
				}
			}
		}
	}
	memset(&channel->active, 0, 0x94);
	channel->active = true;
	channel->wanted = false;
	channel->has_callback = connection->callback != NULL;
	channel->callback_active = connection->callback && connection->callback->active;
	channel->callback_inactive = connection->callback && !connection->callback->active;
	channel->probe_reset_time = NONE;
	channel->sample_time = NONE;
	channel->probe_time = NONE;
	channel->probe_state = 0;
	long delay = 0;
	if (connection->state == 5 && (connection->flags & 8))
		delay = *(long *)((byte *)network_reliable_stream_get(connection->reliable_stream_index) + 0x96c);
	channel->baseline_delay = delay;
	long minimum_delay = *(long *)((byte *)observer->configuration + 0x16c);
	if (delay > minimum_delay) minimum_delay = delay;
	channel->baseline_delay = minimum_delay;
	channel->probe_failures = 0;
	channel->smoothed_delay = minimum_delay;
	channel->smoothed_interval = 0;
	real rate = network_observer_rate_for_size(observer, budget, channel->has_callback, channel->callback_inactive);
	long intervals = real_truncate(minimum_delay * rate * 0.001f) + 1;
	long quotient = minimum_delay * budget / (intervals * 8000);
	long const &kept = quotient;
	long burst = (intervals + 1) * kept;
	long minimum_burst = *(long *)((byte *)observer->configuration + 0xe0);
	long clamped_burst = burst > minimum_burst ? burst : minimum_burst;
	real frame_rate = network_frame_rate();
	bool limited = packet_rate_is_below_limits(frame_rate, rate, observer, channel->wanted, channel->has_callback, channel->callback_inactive);
	channel->budget = budget;
	channel->rate = rate;
	channel->rate_limited = limited;
	channel->burst = clamped_burst;
}

PRIVATE __forceinline long real_to_nearest_long(real arg_0)
{
	struct s_rounded_real
	{
		real input;
		long rounded;
	};
	s_rounded_real local_0;
	local_0.input = arg_0;
	__asm
	{
		fld local_0.input
		fistp local_0.rounded
	}
	return local_0.rounded;
}

// Cuts a channel's budget by a fraction, undoing a running probe, and can first cut the busiest channel.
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
	long reduction = real_to_nearest_long(old_budget * *(real *)((byte *)observer->configuration + 0x198));
	long cap = *(long *)((byte *)observer->configuration + 0x194);
	if (reduction > cap)
		reduction = cap;
	long remaining = old_budget - reduction;
	long minimum_budget = *(long *)((byte *)observer->configuration + 0x14c);
	long budget = remaining > minimum_budget ? remaining : minimum_budget;
	long burst = budget * old_burst / old_budget;
	long floor = *(long *)((byte *)observer->configuration + 0xe0);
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

// Counts a failed probe; every few failures reduce the channel, and many raise its baseline delay.
// @retail 0x7a160
void network_observer_channel_probe_failed(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	channel->probe_failures++;
	if (channel->probe_failures >= *(long *)((byte *)observer->configuration + 0x1e4))
		channel->baseline_delay += *(long *)((byte *)observer->configuration + 0x1e8);
	else if (channel->probe_failures % *(long *)((byte *)observer->configuration + 0x1e0) == 0)
		observer->channel_reduce_bandwidth(index, false);
}

long network_observer_channel_get_received_rate(s_network_observer *observer, long index);

// Judges a probe: 0 when more got through, 1 when it did not help, 2 when the delay rose too far.
// @retail 0x7a1c0
long network_observer_channel_judge_probe(s_network_observer *observer, long index)
{
	long result;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (elapsed >= *(long *)((byte *)observer->configuration + 0x1a0))
	{
		long received = network_observer_channel_get_received_rate(observer, index);
		long tolerance;
		if (!observer->channels[index].has_callback)
			tolerance = *(long *)((byte *)observer->configuration + 0x1d4);
		else
			tolerance = *(long *)((byte *)observer->configuration + 0x1d8);
		bool acceptable = observer->channels[index].smoothed_delay - observer->channels[index].smoothed_interval <= observer->channels[index].baseline_delay + tolerance;
		if (observer->channels[index].smoothed_delay > channel->probe_delay + tolerance)
			result = 2;
		else if (received > channel->probe_received_rate && acceptable)
			result = 0;
		else
		{
			result = 1;
			if (!acceptable)
				network_observer_channel_probe_failed(observer, index);
		}
	}
	else
		result = 1;
	return result;
}

// Returns the bits per second a channel has received in this measurement cycle.
// @retail 0x79560
long network_observer_channel_get_received_rate(s_network_observer *observer, long index)
{
	long result = 0;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (elapsed > 0)
		result = channel->received_bytes * 8000 / elapsed;
	return result;
}

// Returns the bits per second a channel has sent in this measurement cycle.
// @retail 0x795b0
long network_observer_channel_get_sent_rate(s_network_observer *observer, long index)
{
	long result = 0;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (elapsed > 0)
		result = channel->sent_bytes * 8000 / elapsed;
	return result;
}

// Tries a higher burst, budget or rate on a channel held back by it, and tells when none can grow.
// @retail 0x79de0
bool network_observer_channel_start_probe(s_network_observer *observer, long index, bool *exhausted_out)
{
	long budget_limit = 0;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	bool exhausted = false;
	bool changed = false;
	long increase = observer_round(channel->budget * *(real *)((byte *)observer->configuration + 0x190));
	long minimum_step = *(long *)((byte *)observer->configuration + 0x18c);
	long step = increase <= minimum_step ? increase : minimum_step;
	long cap = *(long *)((byte *)observer->configuration + 0x150);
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
	else if (elapsed >= *(long *)((byte *)observer->configuration + 0x1a0))
	{
		if (*(long *)((byte *)observer + 0x4f40) >= *(long *)((byte *)observer + 0x4f44))
		{
			if (*(bool *)((byte *)observer->configuration + 0x144))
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
				channel->probe_state = 2;
				long active = *(long *)((byte *)observer + 0x4f40);
				observer->cycle_reset_pending = true;
				*(long *)((byte *)observer + 0x4f40) = active + 1;
			}
			channel->probe_time = observer_time_get();
		}
	}
	*exhausted_out = exhausted;
	return changed;
}

// Ends a channel's probing and notes the time, so that it waits before the next.
// @retail 0x79d90
void network_observer_channel_reset_probe(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	if (channel->probe_state != 0)
	{
		channel->probe_state = 0;
		channel->probe_reset_time = observer_time_get();
	}
}

// Gives a channel's delay, packet rate, received rate and loss percentage.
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

// Sets a channel's budget, burst and packet rate, and notes whether the rate is a limit.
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

// Returns how much a channel deserves the next probe: more for a long wait, less for a large budget.
// @retail 0x7a2a0
real network_observer_channel_get_probe_priority(s_network_observer *observer, long index)
{
	real result = 0.0f;
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	if (channel->probe_state == 1)
	{
		if (channel->probe_time != NONE)
		{
			long last = channel->probe_time;
			result = (real)((observer_time_get() - last) * *(long *)((byte *)observer->configuration + 0x1cc));
			if (result > *(real *)((byte *)observer->configuration + 0x1c8))
				result = *(real *)((byte *)observer->configuration + 0x1c8);
		}
		else
			result = *(real *)((byte *)observer->configuration + 0x1c8);
		result -= (real)channel->budget * *(real *)((byte *)observer->configuration + 0x1d0);
	}
	return result;
}

// Gives a channel back the budget, burst and rate it had before its probe.
// @retail 0x7a110
void network_observer_channel_undo_probe(s_network_observer *observer, long index)
{
	s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
	if (channel->probe_pending)
	{
		network_observer_channel_set_rate(observer, index, channel->saved_budget, channel->saved_burst, channel->saved_rate);
		channel->probe_pending = false;
		channel->probe_state = 1;
	}
}

// Moves a channel's probing on: gets it ready, judges a running probe or starts the next one.
// @retail 0x7a330
void network_observer_channel_update_probe(s_network_observer *observer, long index)
{
	if (observer->channels[index].probe_state == 0)
	{
		long elapsed = 0;
		long last = observer->channels[index].probe_reset_time;
		if (last != NONE) elapsed = observer_time_get() - last;
		if (observer->channels[index].probe_reset_time == NONE || elapsed >= *(long *)((byte *)observer->configuration + 0x1f0))
		{
			if (observer->channels[index].constrained_cycles >= *(long *)((byte *)observer->configuration + 0x1ec))
			{
				observer->channels[index].probe_state = 1;
				observer->cycle_reset_pending = true;
			}
		}
	}
	else if (observer->channels[index].unconstrained_cycles > 0)
		network_observer_channel_reset_probe(observer, index);
	else if (observer->channels[index].probe_state == 2)
	{
		switch (network_observer_channel_judge_probe(observer, index))
		{
		case 0:
			observer->channels[index].probe_state = 3;
			break;
		case 1:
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
		if (!observer->channels[index].has_callback) tolerance = *(long *)((byte *)observer->configuration + 0x1d4);
		else tolerance = *(long *)((byte *)observer->configuration + 0x1d8);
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

// Ends a measurement cycle: notes which channels were held back, clears the counters and starts anew.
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

// Adds a received packet to a channel's bytes and smoothed delay, and ends a back off that has run out.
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
	channel->smoothed_delay += (delay - channel->smoothed_delay) >> *(long *)((byte *)observer->configuration + 0x170);
	channel->smoothed_interval += (interval - channel->smoothed_interval) >> *(long *)((byte *)observer->configuration + 0x170);
	if (channel->backoff)
	{
		long delay = channel->smoothed_delay > channel->backoff_delay ? channel->smoothed_delay : channel->backoff_delay;
		long started = channel->backoff_time;
		if (observer_time_get() - started >= *(long *)((byte *)observer->configuration + 0x17c) * delay)
		{
			network_observer_channel_set_rate(observer, index, channel->backoff_budget, channel->backoff_burst, channel->backoff_rate);
			channel->backoff = false;
		}
	}
	else if (channel->loss_penalty > 0)
		channel->loss_penalty--;
}

// Measures the channels' rates when a cycle is over or a rate has changed, then starts a new cycle.
// @retail 0x79260
void network_observer_update_bandwidth_cycle(s_network_observer *observer)
{
	long started = observer->cycle_start_time;
	long elapsed = observer_time_get() - started;
	if (observer->cycle_reset_pending || elapsed >= *(long *)((byte *)observer->configuration + 0x19c))
	{
		if (observer->undo_probes_pending)
		{
			for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
			{
				s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[index];
				if (channel->state && channel->active && (channel->probe_state == 2 || channel->probe_state == 3))
					network_observer_channel_undo_probe(observer, index);
			}
		}
		else if (elapsed >= *(long *)((byte *)observer->configuration + 0x1a4))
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
					bool enough = !channel->budget_limited || received >= *(long *)((byte *)observer->configuration + 0x1a8);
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
						rate = channel->sent_bytes * 8000 / age;
					rate_total += rate;
				}
			}
			if (sample_count > 0)
			{
				if (observer->smoothed_bandwidth != NONE)
					observer->smoothed_bandwidth = observer->smoothed_bandwidth + ((rate_total - observer->smoothed_bandwidth) >> observer->configuration->bandwidth_smoothing_shift);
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

// Sets how many members voice may reach in the two kinds of voice mode, from the estimated bandwidth.
// @retail 0x7a740
void network_observer_set_voice_capacities(s_network_observer *observer)
{
	long upper = 0;
	long lower = 0;
	bool found_lower = false;
	bool found_upper = false;
	s_network_observer *const *observer_reference = &observer;
	for (long index = 16; index > 0; index--)
	{
		if (!found_upper && (*observer_reference)->estimated_bandwidth >= g_network_configuration.levels[1].values[index])
		{
			upper = index;
			found_upper = true;
		}
		if (!found_lower && (*observer_reference)->estimated_bandwidth >= g_network_configuration.levels[0].values[index])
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

// Sets how far voice must hold back, from the channels that back off or are held back by their budget.
// @retail 0x7a4a0
void network_observer_set_voice_restriction(s_network_observer *observer)
{
	bool backoff = false;
	bool active_callback = false;
	bool limited_callback = false;
	long mode = 0;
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
		mode = 1 + (backoff != false);
	else if (g_network_configuration.can_restrict_voice_routing && (backoff || limited_callback))
		mode = 1;
	if (g_voice_globals.initialized)
		g_voice_globals.routing_restriction = mode;
}


#include "array_sort.h"

// Orders channels so that those with the highest probe priority come first.
// @retail 0x78a90
bool __stdcall probe_priority_compare(long first, long second, const void *context)
{
	const real *values = (const real *)context;
	return values[first] < values[second];
}

/* retail inlines the two sessions' getters (network_session_manager_get_party,
   network_session_manager_get_match) into 0x78ac0 */
static inline bool observer_session_a_get(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.session_a;
		if (current->state)
		{
			*session = current;
			result = true;
		}
	}
	return result;
}

static inline bool observer_session_b_get(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *other = (c_network_game_session *)g_session_lifecycle_state.session_b;
		if (other->state)
		{
			*session = other;
			result = true;
		}
	}
	return result;
}

// Runs the bandwidth control: starts and stops it for channels, probes for more and reduces on delay.
// @retail 0x78ac0
void network_observer_control_bandwidth(s_network_observer *observer)
{
	byte enabled = observer->bandwidth_control_enabled;
	long i = 0;
	byte *local_0 = (byte *)observer->channels + 0x48c;
	for (; i < MAXIMUM_OBSERVER_CHANNELS; i++, local_0 += sizeof(s_network_observer_channel))
	{
		s_network_observer_channel *base = (s_network_observer_channel *)(local_0 - 0x48c);
		s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)base;
		if (channel->state)
		{
			s_link_connection *connection = link_connection_get(base->connection_index);
			/* the casts and the `? 1 : 0` make retail's byte compares (cmp reg8, [channel+2]/[channel+3]); without
			   them the flags compile as movzx + dword compares */
			if (channel->active && (!enabled || connection->state != 5 ||
				(bool)(connection->callback != NULL) != (bool)channel->has_callback ||
				(bool)(connection->callback && connection->callback->active ? 1 : 0) != (bool)channel->callback_active))
			{
				channel->active = false;
				observer->cycle_reset_pending = true;
			}
			if (connection->state == 5 && enabled && !channel->active)
			{
				network_observer_channel_start_bandwidth(observer, i);
				observer->cycle_reset_pending = true;
			}
			if (channel->active)
			{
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
					case 1: found = observer_session_a_get(&session); break;
					case 2: found = observer_session_b_get(&session); break;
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
	i = 0;
	local_0 = (byte *)observer->channels + 0x4f4;
	for (; i < MAXIMUM_OBSERVER_CHANNELS; i++, local_0 += sizeof(s_network_observer_channel))
	{
		s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)(local_0 - 0x4f4);
		if (channel->state && channel->active && channel->probe_pending)
		{
			long tolerance;
			if (!channel->has_callback)
				tolerance = *(long *)((byte *)observer->configuration + 0x1d4);
			else
				tolerance = *(long *)((byte *)observer->configuration + 0x1dc);
			if (channel->smoothed_delay - channel->smoothed_interval > channel->probe_delay + tolerance)
				observer->channel_reduce_bandwidth(i, true);
		}
	}
	long last = observer->probe_update_time;
	if (observer_time_get() - last >= *(long *)((byte *)observer->configuration + 0x148))
	{
		real values[MAXIMUM_OBSERVER_CHANNELS];
		long indices[MAXIMUM_OBSERVER_CHANNELS];
		long count = 0;
		memset(values, 0, sizeof(values));
		*(long *)((byte *)observer + 0x4f40) = 0;
		for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
		{
			s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)&observer->channels[i];
			if (channel->state && channel->active)
			{
				indices[count++] = i;
				values[i] = network_observer_channel_get_probe_priority(observer, i);
			}
		}
		/* retail passes the stack slot the rounded value was stored to (before the clamp) as the third argument,
		   which the sort ignores; `maximum` is never written, and its own scope lets it share that slot */
		long limit = observer_round(count * *(real *)((byte *)observer->configuration + 0x1c4));
		*(long *)((byte *)observer + 0x4f44) = limit;
		if (limit < 1) limit = 1;
		else if (limit > *(long *)((byte *)observer->configuration + 0x1c0))
			limit = *(long *)((byte *)observer->configuration + 0x1c0);
		*(long *)((byte *)observer + 0x4f44) = limit;
		{
			c_array_sorter sorter;
			sorter.sort_4byte(indices, count, probe_priority_compare, values);
		}
		for (long i = 0; i < count; i++) network_observer_channel_update_probe(observer, indices[i]);
		network_observer_update_bandwidth_cycle(observer);
		byte *local_1 = (byte *)observer->channels + 0x4dc;
		long local_2 = MAXIMUM_OBSERVER_CHANNELS;
		do
		{
			s_observer_bandwidth_channel *channel = (s_observer_bandwidth_channel *)(local_1 - 0x4dc);
			if (channel->state && channel->active && channel->probe_state == 3)
			{
				channel->probe_state = 1;
				channel->probe_failures = 0;
			}
			local_1 += sizeof(s_network_observer_channel);
		} while (--local_2);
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

static __forceinline real observer_budget_rate(s_network_observer *observer, long size, bool limit)
{
	real frame_rate = network_frame_rate();
	long count = observer->configuration->callback_payload_bytes;
	real ratio = (real)size / (real)(count * 8 + 0x168);
	long rate_count = observer->configuration->rate_count;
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

static __forceinline long network_observer_list_budget_channels(s_network_observer *arg_0, long *arg_1, long arg_2)
{
    long local_0 = 0;
    byte *local_2 = (byte *)&arg_0->channels[0] + 0x484;
    for (long local_1 = 0; local_1 < arg_2; local_1++, local_2 += sizeof(s_network_observer_channel))
    {
        *(long *)(local_2 - 4) = NONE;
        *(real *)local_2 = -1.0f;
        *(long *)(local_2 + 4) = NONE;
        if (*(long *)(local_2 - 0x484) == 7 && *(long *)(local_2 - 0x478) != NONE && link_connection_get(*(long *)(local_2 - 0x478))->callback)
            arg_1[local_0++] = local_1;
    }
    return local_0;
}

static __forceinline long network_statistics_get_kilobits(s_network_statistics *arg_0)
{
    real local_0 = (real)arg_0->total.bytes * arg_0->rate_scale;
    local_0 *= 8.0f;
    local_0 *= 1.0f / 1024.0f;
    return observer_round(local_0);
}

// @retail 0x779f0
void network_observer_update_channel_budgets(s_network_observer *observer)
{
	if (observer_time_since(observer->budget_update_time) >= *(long *)((byte *)observer->configuration + 0x118))
	{
		bool congested = false;
		if (observer->bandwidth_control_enabled)
		{
			long count = 0;
			long losses = 0;
			byte *local_0 = (byte *)&observer->channels[0] + 0x46c;
			for (long local_1 = MAXIMUM_OBSERVER_CHANNELS; local_1 > 0; local_1--, local_0 += sizeof(s_network_observer_channel))
			{
				if (*(long *)(local_0 - 0x46c) == 7 && *(long *)local_0 <= *(long *)((byte *)observer->configuration + 0x100))
				{
					count++;
					if ((real)*(long *)(local_0 - 4) / (real)*(long *)(local_0 - 0x10c) >=
						*(real *)((byte *)observer->configuration + 0x104)) losses++;
				}
			}
			if (count > 0 && (real)losses / (real)count >= *(real *)((byte *)observer->configuration + 0x11c))
				congested = true;
		}
		if (congested)
		{
			observer->clear_tick_count = 0;
			long count = observer->congested_tick_count + 1;
			long limit = *(long *)((byte *)observer->configuration + 0x130);
			observer->congested_tick_count = count > limit ? limit : count;
		}
		else
		{
			observer->congested_tick_count = 0;
			long count = observer->clear_tick_count + 1;
			long limit = *(long *)((byte *)observer->configuration + 0x130);
			observer->clear_tick_count = count > limit ? limit : count;
		}
		if (*(volatile byte *)&observer->bandwidth_control_enabled)
		{
			s_network_statistics *statistics = &observer->statistics_sent;
			network_statistics_update(statistics);
			long rate = network_statistics_get_kilobits(statistics);
			if (observer->congested_tick_count >= *(long *)((byte *)observer->configuration + 0x120))
			{
				if (observer_time_since(observer->budget_reduction_time) >= *(long *)((byte *)observer->configuration + 0x128))
				{
					long budget = observer->budget_floor;
					long reduced = rate - *(long *)((byte *)observer->configuration + 0x124);
					long minimum = observer->configuration->minimum_shared_budget;
					if (budget > reduced) budget = reduced;
					budget = budget > minimum ? budget : minimum;
					observer->budget_floor = budget;
					observer->total_budget = budget;
					observer->budget_ceiling = observer->budget_ceiling > rate ? rate : observer->budget_ceiling;
					observer->budget_reduction_time = observer_time_get();
				}
			}
			else if (observer->clear_tick_count >= *(long *)((byte *)observer->configuration + 0x12c))
			{
				if (rate > observer->budget_floor) observer->budget_floor = rate;
				/* the sum is formed through a reference in each arm: both arms start from the 0x140 word */
				long budget;
				long &sum = budget;
				if (observer->is_rate_limited)
				{
					sum = *(long *)((byte *)observer->configuration + 0x140);
					sum += observer->total_budget;
				}
				else
				{
					sum = *(long *)((byte *)observer->configuration + 0x140);
					sum += rate;
				}
				if (budget > observer->total_budget && budget + *(long *)((byte *)observer->configuration + 0x13c) < observer->budget_ceiling)
				{
					observer->total_budget = budget;
					observer->clear_tick_count = 0;
				}
			}
		}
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
			*(long *)((byte *)channel + 0x480) = observer->channel_budget;
			*(real *)((byte *)channel + 0x484) = connection->callback && connection->callback->active ? observer->active_channel_rate : observer->inactive_channel_rate;
			long budget = *(long *)((byte *)channel + 0x480);
			if (budget >= 0)
			{
				long delay = 0;
				if (connection->state == 5 && (connection->flags & 8))
					delay = *(long *)((byte *)network_reliable_stream_get(connection->reliable_stream_index) + 0x96c);
				long interval = 0;
				if (connection->state == 5 && (connection->flags & 8))
					interval = *(long *)((byte *)network_reliable_stream_get(connection->reliable_stream_index) + 0x970);
				long burst = (delay + 2 * interval) * budget / 8000;
				long minimum = *(long *)((byte *)observer->configuration + 0xe0);
				*(long *)((byte *)channel + 0x488) = burst > minimum ? burst : minimum;
			}
			else *(long *)((byte *)channel + 0x488) = NONE;
		}
		observer->budget_update_time = observer_time_get();
	}
}

// Closes and frees the connection of every channel but keeps the channels.
// @retail 0x78880
void __stdcall network_observer_dispose_connections(void *p)
{
	s_network_observer *observer = (s_network_observer *)p;
	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		s_network_observer_channel *channel = &observer->channels[i];
		if (channel->state)
		{
			s_link_connection *connection = link_connection_get(channel->connection_index);
			if (connection->state > 2)
			{
				link_connection_close(connection, 3);
				network_observer_update_connection(observer, i);
			}
			link_connection_dispose(link_connection_get(channel->connection_index));
			channel->connection_index = NONE;
		}
	}
}

void link_connection_connect(s_network_address_and_port const *address, s_link_connection *connection, bool initiator);
long network_clock_elapsed(long time);

// Starts a channel's next connection attempt when it is due, or gives up after the last one.
// @retail 0x776a0
void s_network_observer::channel_advance_connection(long channel_index)
{
	s_network_observer *observer = this;
	long const *index_reference = &channel_index;
	s_network_observer_channel *channel = &observer->channels[*index_reference];
	if (!channel->state || channel->connection_index == NONE) return;
	s_link_connection *connection = link_connection_get(channel->connection_index);
	if (channel->state == 1)
	{
		long started = channel->time;
		if (observer_time_get() - started >= *(long *)((byte *)observer->configuration + 0x6c))
		{
			network_observer_set_channel_state(observer, 2, channel_index);
			channel->attempts = 0;
			channel->owner_flags = 0;
			channel->owner_index = NONE;
			network_observer_channel_forget_address(observer, channel_index, false, 0);
			network_observer_channel_check_connect(observer, channel_index);
			network_observer_update_connection(observer, channel_index);
			observer->channel_advance_connection(channel_index);
		}
	}
	if (channel->state == 4 && (channel->flags & 1))
	{
		network_observer_set_channel_state(observer, 5, channel_index);
		channel->attempts = 0;
	}
	if (channel->state == 2 || channel->state == 5 || channel->state == 9)
	{
		bool wanted = false;
		long count;
		long *delays;
		if (channel->state == 2)
		{
			count = *(long *)observer->configuration;
			delays = (long *)((byte *)observer->configuration + 4);
		}
		else if (!(channel->flags & 4))
		{
			count = *(long *)((byte *)observer->configuration + 0x24);
			delays = (long *)((byte *)observer->configuration + 0x28);
		}
		else
		{
			count = *(long *)((byte *)observer->configuration + 0x48);
			delays = (long *)((byte *)observer->configuration + 0x4c);
		}
		if (channel->attempts || (channel->flags & 4))
		{
			for (long i = 0; i < MAXIMUM_OBSERVER_OWNERS; i++)
				if ((channel->owner_mask & (1 << i)) && observer->owners[i].active->channel_may_send(channel_index, (channel->flags >> 2) & 1))
					wanted = true;
			if (!wanted)
			{
				if (network_observer_channel_stalled(observer, channel_index, 0))
				{
					network_observer_channel_forget_address(observer, channel_index, false, 0);
					network_observer_set_channel_state(observer, 1, channel_index);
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
			network_observer_channel_forget_address(observer, channel_index, false, 0);
			network_observer_set_channel_state(observer, 1, channel_index);
			due = false;
		}
		if (due)
		{
			if (channel->state == 2)
			{
				if (network_observer_channel_find_address(observer, channel_index))
					network_observer_set_channel_state(observer, 3, channel_index);
				else
					network_observer_set_channel_state(observer, 1, channel_index);
			}
			else
			{
				s_network_address_and_port *address = &channel->address;
				s_network_address_and_port *const &kept = address;
				link_connection_connect(kept, connection, true);
				if (channel->state == 5)
					network_observer_set_channel_state(observer, 6, channel_index);
				else
					network_observer_set_channel_state(observer, 8, channel_index);
			}
		}
	}
}

bool transport_security_resolve_address(const s_network_address_and_port *address, long local, long *index_out, XNKID *kid_out, XNKEY *key_out, XNADDR *xnaddr_out);
bool link_connection_flags_valid(dword flags);
void link_connection_establish(s_link_connection *connection, long remote_sequence);

static __forceinline bool transport_address_is_own_machine(const s_network_address_and_port *arg_0)
{
	if (arg_0->address_length == 4)
		return arg_0->ipv4_address == 0x7f000001;
	return false;
}

// Accepts a connect request from a machine the observer has a channel to, or refuses it with a reason.
// @retail 0x785d0
void __stdcall network_observer_answer_connect_request(void *unknown10, s_network_address_and_port const *address, void const *message)
{
	union { XNKID motion_sample; long refusal_message[2]; } local_2;
	s_network_observer *observer = (s_network_observer *)unknown10;
	const long *request = (const long *)message;
	long failure;
	if (transport_security_get_connect_status(address) != 2)
	{
		failure = 4;
		goto local_1;
	}
	{
		if (transport_address_is_own_machine(address))
			goto local_3;
		dword flags = request[1];
		if (flags & 0xc0)
			goto local_3;
		dword connection_flags = 0;
		if (flags & 2) connection_flags |= 1; else connection_flags &= ~1;
		if (flags & 1) connection_flags |= 2; else connection_flags &= ~2;
		if (flags & 4) connection_flags |= 4; else connection_flags &= ~4;
		if (flags & 8) connection_flags |= 8; else connection_flags &= ~8;
		if (flags & 16) connection_flags |= 16; else connection_flags &= ~16;
		if (flags & 32) connection_flags |= 32; else connection_flags &= ~32;
		if (!link_connection_flags_valid(connection_flags))
		{
local_3:
			failure = 1;
			goto local_1;
		}
		long key_index;
		XNKEY key;
		XNADDR remote;
		if (transport_security_resolve_address(address, false, &key_index, &local_2.motion_sample, &key, &remote))
		{
			for (long index = 0; index < MAXIMUM_OBSERVER_CHANNELS; index++)
			{
				s_network_observer_channel *channel = &observer->channels[index];
				if (channel->state && !memcmp(&remote, channel->remote_id, sizeof(remote)) && channel->owner_mask)
				{
					s_link_connection *connection = link_connection_get(channel->connection_index);
					s_network_address_and_port previous;
					link_connection_get_address(connection, &previous);
					dword sequence_delta = request[0] - connection->remote_sequence;
					if (connection->state > 2)
					{
						if (!transport_address_is_equal(&previous, address, false))
						{
							XNKID old_id;
							XNADDR old_remote;
							long local_0;
							transport_security_resolve_address(&previous, false, &local_0, &old_id, NULL, &old_remote);
							transport_security_get_connect_status(&previous);
							link_connection_close(connection, 6);
						}
						else if (connection->remote_sequence != NONE && sequence_delta > 0)
							link_connection_close(connection, 6);
					}
					if (connection->state <= 2)
					{
						transport_security_connect(address);
						channel->address = *address;
						channel->key_index = key_index;
						channel->id = *(s_network_session_id *)&local_2.motion_sample;
						channel->key = key;
						channel->owner_index = NONE;
						link_connection_connect(address, connection, false);
						network_observer_set_channel_state(observer, 6, index);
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
	failure = 3;
local_1:
	local_2.refusal_message[0] = request[0];
	local_2.refusal_message[1] = failure;
	network_message_of_band_queue(observer->link, (long)address, 5, sizeof(local_2), local_2.refusal_message);
}



// @retail 0x76a40
void network_observer_request_channel(s_network_observer *observer, long index)
{
	s_network_observer_channel *channel = &observer->channels[index];
	if (channel->connection_index != NONE)
	{
		if (channel->state == 1)
		{
			network_observer_set_channel_state(observer, 2, index);
			channel->attempts = 0;
		}
		channel->flags |= 1;
		network_observer_channel_check_connect(observer, index);
		network_observer_update_connection(observer, index);
		observer->channel_advance_connection(index);
	}
}

// @retail 0x75da0
void network_observer_update(s_network_observer *observer)
{
	for (long i = 0; i < MAXIMUM_OBSERVER_CHANNELS; i++)
	{
		s_network_observer_channel *channel = &observer->channels[i];
		if (channel->state)
		{
			if (!channel->owner_mask && network_observer_channel_stalled(observer, i, 14))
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
			long connection = link_connection_allocate((long)name, 0x38);
			channel->connection_index = connection;
			if (connection != NONE) link_connection_get(connection)->owner = (c_connection_owner *)observer;
			network_observer_channel_check_connect(observer, i);
			network_observer_update_connection(observer, i);
			observer->channel_advance_connection(i);
		}
	}
}
