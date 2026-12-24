// @flags /O2 /Ob1 /arch:SSE /Gr
// The network observer times outgoing packets in video refresh intervals. It divides each
// channel's available bytes between queued voice and the data that connection clients send.

#include "base_definitions.h"
#include "network_configuration_records.h"
#include "session_channel_observer.h"
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"

extern short g_video_refresh_rate;
extern s_connection_counter g_main_time_last_frame_vblank_count;

bool network_observer_channel_has_host(s_network_observer *observer, long channel_index);
bool network_observer_channel_has_voice(long channel_index, bool target, long *bandwidth);
long __stdcall network_observer_channel_write_voice(long channel_index, long capacity, byte *output);
long link_connection_get_reliable_window(s_link_connection *connection);
long link_connection_get_reliable_bytes(s_link_connection *connection);
long link_connection_get_reliable_pending(s_link_connection *connection);
bool link_connection_owner_active(s_link_connection *connection);

struct s_channel_send_clock
{
	long last_send_time;
	byte field_474[4];
	__int64 last_send_vblank_count;
	inline bool is_behind(long step, __int64 limit) const { return last_send_vblank_count + step <= limit; }
};

struct s_channel_send_limits_view
{
	byte field_0[0x470];
	s_channel_send_clock counter;
	long base_budget;
	real base_rate;
	long base_burst;
	bool active;
	bool wanted;
	bool has_callback;
	byte field_48f[5];
	long budget;
	long burst;
	real rate;
	bool field_4a0;
	bool budget_limited;
	bool burst_limited;
	byte field_4a3[0x4dc - 0x4a3];
	long probe_state;
};

// The conversion uses the processor's current rounding mode.
static __forceinline long nearest_long_from_real(real value)
{
	long rounded;
	__asm
	{
		fld value
		fistp rounded
	}
	return rounded;
}

static __forceinline long network_observer_channel_from_connection(s_network_observer *observer, long index)
{
	long result = NONE;
	for (long channel_index = 0; channel_index < MAXIMUM_OBSERVER_CHANNELS; channel_index++)
	{
		s_network_observer_channel *channel = &observer->channels[channel_index];
		if (channel->state && channel->connection_index == index)
		{
			result = channel_index;
			break;
		}
	}
	return result;
}

// link_connection_update asks whether a packet is due after polling clients for ordinary and
// priority data. On success, this writes the voice data and returns the remaining stream capacity
// in bytes, along with the reliability and padding decisions.
// @retail 0x75fc0
bool s_network_observer::connection_v05(long connection_index,
	bool ordinary, bool priority, bool reliable, bool *send_reliable, bool *pad,
	long *capacity, long *voice_size, long voice_capacity, byte *voice_data)
{
	s_network_observer *self = this;
	long channel_index = network_observer_channel_from_connection(self, connection_index);
	bool send = false;
	if (channel_index != NONE)
	{
		s_link_connection *connection = link_connection_get(connection_index);
		long packet_bytes = NONE;
		long payload_bytes = NONE;
		s_channel_send_clock *counter = &((s_channel_send_limits_view *)&self->channels[channel_index])->counter;
		bool pad_packet = false;
		bool host_or_local = false;
		// A channel to or from the host gets a reliable packet after the idle timeout.
		if (network_observer_channel_has_host(self, channel_index))
		{
			priority = true;
			reliable = true;
			host_or_local = true;
		}
		long voice_needed;
		bool has_voice = network_observer_channel_has_voice(channel_index, false, &voice_needed);
		long now = time_now();
		__int64 counter_snapshot = *(__int64 *)&g_main_time_last_frame_vblank_count;
		long send_interval = NONE;
		bool use_budget = (connection->callback || has_voice) && !host_or_local;
		bool channel_active = ((s_channel_send_limits_view *)&self->channels[channel_index])->active;
		bool needs_padding = false;
		real packet_rate = -1.0f;
		long bits_per_second = NONE;
		long burst_limit = NONE;
		if (channel_active && !host_or_local)
		{
			if (((s_channel_send_limits_view *)&self->channels[channel_index])->wanted && ((s_channel_send_limits_view *)&self->channels[channel_index])->probe_state == 2)
			{
				needs_padding = true;
				use_budget = true;
			}
			else if (((s_channel_send_limits_view *)&self->channels[channel_index])->has_callback)
				needs_padding = true;
		}
		if (!host_or_local)
		{
			if (use_budget)
			{
				if (channel_active)
					packet_rate = ((s_channel_send_limits_view *)&self->channels[channel_index])->rate;
				else if (connection->callback)
					packet_rate = ((s_channel_send_limits_view *)&self->channels[channel_index])->base_rate;
				else
					packet_rate = g_network_configuration.voice_packet_rate;
			}
			else if (!ordinary)
				packet_rate = priority ? 4.0f : 0.0f;
		}
		// When free slots fall below the configured threshold, the reliable window limits the rate.
		if (connection->state == 5 && !host_or_local)
		{
			long window_size = 0;
			if (connection->flags & 8)
				window_size = 128;
			long free_slots = link_connection_get_reliable_window(connection);
			real window_ratio = (real)free_slots /
				((real)window_size * *(real *)((byte *)self->configuration + 0x90));
			if (window_ratio < 1.0f)
			{
				real interval_seconds = *(real *)((byte *)self->configuration + 0x94) +
					(1.0f - window_ratio) * (*(real *)((byte *)self->configuration + 0x98) -
					*(real *)((byte *)self->configuration + 0x94));
				if (!(packet_rate > 0.0f && 1.0f / interval_seconds > packet_rate))
					packet_rate = 1.0f / interval_seconds;
			}
		}
		if (use_budget)
		{
			bits_per_second = channel_active ? ((s_channel_send_limits_view *)&self->channels[channel_index])->budget : ((s_channel_send_limits_view *)&self->channels[channel_index])->base_budget;
			burst_limit = channel_active ? ((s_channel_send_limits_view *)&self->channels[channel_index])->burst : ((s_channel_send_limits_view *)&self->channels[channel_index])->base_burst;
			reliable = true;
		}
		long elapsed_vblanks = g_main_time_last_frame_vblank_count.low - (long)counter->last_send_vblank_count;
		long refresh_rate = g_video_refresh_rate;
		if (refresh_rate <= 0)
			refresh_rate = 60;
		if (elapsed_vblanks < 0)
		{
			counter->last_send_vblank_count = *(__int64 *)&g_main_time_last_frame_vblank_count;
			counter->last_send_time = now;
			elapsed_vblanks = 0;
		}
		bool can_send = true;
		// A negative rate allows an immediate send. Zero suppresses the packet.
		if (packet_rate > 0.0f)
		{
			send_interval = nearest_long_from_real((real)refresh_rate / packet_rate);
			can_send = elapsed_vblanks >= send_interval;
		}
		else if (packet_rate == 0.0f)
			can_send = false;
		if (can_send && bits_per_second >= 0)
		{
			packet_bytes = (elapsed_vblanks * bits_per_second / refresh_rate) / 8;
			// The budget must cover 45 bytes of overhead and at least 48 bytes of payload.
			payload_bytes = packet_bytes - 45;
			if (payload_bytes < 48)
				can_send = false;
		}
		if (can_send)
		{
			if (send_interval >= 0)
			{
				counter->last_send_time = now;
				counter->last_send_vblank_count += send_interval;
				// Skipping missed intervals prevents a burst of late packets.
				if (counter->is_behind(send_interval, counter_snapshot))
					counter->last_send_vblank_count = counter_snapshot;
			}
			send = true;
			if (needs_padding)
				pad_packet = true;
			if (burst_limit >= 0 && packet_bytes >= 0)
			{
				long pending_bytes = link_connection_get_reliable_bytes(connection);
				long pending_messages = link_connection_get_reliable_pending(connection);
				if (pending_messages > 0 && pending_bytes + packet_bytes > burst_limit)
				{
					long burst_remaining = burst_limit - pending_bytes;
					long headroom = burst_remaining - 45;
					// The remaining budget must cover the average size of a pending packet.
					// Packets acknowledged ahead of a gap still count until the gap closes.
					if (burst_remaining < pending_bytes / pending_messages)
						send = false;
					else if (headroom < 48)
						send = false;
					else
						payload_bytes = headroom;
					if (((s_channel_send_limits_view *)&self->channels[channel_index])->active)
						((s_channel_send_limits_view *)&self->channels[channel_index])->burst_limited = true;
				}
			}
			if (send)
			{
				long voice_bytes;
				if (has_voice)
				{
					real voice_share = 1.0f;
					// With a byte budget, ordinary data limits the share available to voice.
					// The default shares are 25% for an active owner, 50% for an
					// inactive owner and 75% for a connection without a callback.
					if (ordinary)
					{
						if (connection->callback)
						{
							if (link_connection_owner_active(connection))
								voice_share = *(real *)((byte *)self->configuration + 0xe4);
							else
								voice_share = *(real *)((byte *)self->configuration + 0xe8);
						}
						else
							voice_share = *(real *)((byte *)self->configuration + 0xec);
					}
					long voice_limit = payload_bytes >= 0 ? nearest_long_from_real((real)payload_bytes * voice_share) : 512;
					if (voice_limit > voice_capacity)
						voice_limit = voice_capacity;
					if (((s_channel_send_limits_view *)&self->channels[channel_index])->active && voice_limit < voice_needed)
						((s_channel_send_limits_view *)&self->channels[channel_index])->budget_limited = true;
					voice_bytes = network_observer_channel_write_voice(channel_index, voice_limit, voice_data);
				}
				else
					voice_bytes = 0;
				long stream_bytes;
				if (payload_bytes >= 0)
				{
					// The stream keeps at least 48 bytes even if voice uses the whole payload budget.
					stream_bytes = payload_bytes - voice_bytes;
					if (stream_bytes <= 48)
						stream_bytes = 48;
				}
				else
					stream_bytes = 0x600;
				// Voice and the stream share 1,302 bytes. The stream capacity
				// rounds down to a multiple of eight.
				long stream_limit = 0x516 - voice_bytes;
				stream_limit -= stream_limit % 8;
				if (stream_limit >= 0)
				{
					if (stream_bytes > 8)
						stream_bytes -= stream_bytes % 8;
					if (stream_bytes > stream_limit)
						stream_bytes = stream_limit;
					*capacity = stream_bytes;
					*voice_size = voice_bytes;
					*send_reliable = reliable;
					*pad = pad_packet;
				}
				else
					send = false;
			}
		}
	}
	return send;
}
