// @flags /O2 /Ob1 /arch:SSE /Gr
// The network observer times outgoing packets in video refresh intervals. It divides each
// channel's available bytes between queued voice and the data that connection clients send.
// Start at s_network_observer::build_packet. The records above it describe the channel's
// send clock and the limits on its rate, bandwidth and bytes awaiting acknowledgement.

#include "base_definitions.h"
#include "network_configuration_records.h"
#include "session_channel_observer.h"
#include "bitstream.h"
#include "layout_checks.h"
#include "simulation_event_dispatch_and_controls.h"
#include "main_frame_timing.h"
#include "link_connection.h"
#include "network_observer_voice.h"
#include "network_streams.h"
#include "x87_round.h"

/* A channel's send clock tracks its packet schedule. It can advance even when the burst limit prevents a send.
   The count of video refreshes (vertical blanks, or vblanks) paces the packets.
   time gets the current time in milliseconds at each advance, but nothing
   reads it. In s_network_observer_channel the two fields are send_clock_time and send_clock_vblank_count. */
struct s_channel_send_clock
{
	long time;
	byte padding_before_vblank_count[4];
	__int64 vblank_count;
	inline bool is_behind(long interval, __int64 current_vblank) const
	{
		return vblank_count + interval <= current_vblank;
	}
};

/* The part of an s_network_observer_channel that paces its packets: the send clock, and the limits and flags under
   the names that they have there. Reading them from the channel itself changes the code. */
struct s_channel_send_limits_view
{
	byte connection_fields[offsetof(s_network_observer_channel, send_clock_time)];
	s_channel_send_clock send_clock;
	long shared_budget;
	real shared_rate;
	long shared_burst;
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
	byte measurement_fields[offsetof(s_network_observer_channel, probe_state) - offsetof(s_network_observer_channel, sent_bytes)];
	long probe_state;
};
CHECK_OFFSET(s_channel_send_limits_view, send_clock, offsetof(s_network_observer_channel, send_clock_time));
CHECK_OFFSET(s_channel_send_limits_view, budget, offsetof(s_network_observer_channel, budget));
CHECK_OFFSET(s_channel_send_limits_view, probe_state, offsetof(s_network_observer_channel, probe_state));

#define SEND_LIMITS(observer, index) ((s_channel_send_limits_view *)&(observer)->channels[index])

enum
{
	k_packet_payload_bytes = 1302,          /* what the stream and the voice of a packet share */
	k_minimum_payload_bytes = 48,           /* less is not worth a packet */
	k_stream_alignment_bytes = 8
};

#define k_priority_packets_per_second 4.0f
#define k_immediate_packet_rate -1.0f

// Returns the first occupied channel for this connection, or NONE.
static __forceinline long network_observer_channel_from_connection(s_network_observer *observer, long connection_index)
{
	long result = NONE;
	for (long channel_index = 0; channel_index < MAXIMUM_OBSERVER_CHANNELS; channel_index++)
	{
		s_network_observer_channel *channel = &observer->channels[channel_index];
		if (channel->state != _network_observer_channel_state_free && channel->connection_index == connection_index)
		{
			result = channel_index;
			break;
		}
	}
	return result;
}

// Return true if the connection should send a packet now. link_connection_update calls this
// after polling clients for ordinary and priority data. On success, write any queued voice
// that fits and set the voice byte count, remaining stream capacity in bytes, reliability
// and padding decisions.
// @retail 0x75fc0
bool s_network_observer::build_packet(long connection_index,
	bool ordinary, bool priority, bool reliable, bool *send_reliable, bool *pad,
	long *capacity, long *voice_size, long voice_capacity, void *voice_data)
{
	// Find the channel that owns this connection and its send clock.
	s_network_observer *self = this;
	long channel_index = network_observer_channel_from_connection(self, connection_index);
	bool send = false;
	if (channel_index != NONE)
	{
		s_link_connection *connection = link_connection_get(connection_index);
		long packet_bytes = NONE;
		long payload_bytes = NONE;
		s_channel_send_clock *send_clock = &SEND_LIMITS(self, channel_index)->send_clock;
		bool pad_packet = false;
		bool host_keepalive = false;

		// A channel to or from the host gets a reliable packet after a gap in reliable sends.
		if (network_observer_channel_needs_host_keepalive(self, channel_index))
		{
			priority = true;
			reliable = true;
			host_keepalive = true;
		}

		// Check for queued voice before deciding whether the channel needs a budget. A connection has a
		// callback while the simulation uses it.
		long voice_needed;
		bool has_voice = network_observer_channel_has_voice(channel_index, false, &voice_needed);
		long now = time_now();
		__int64 current_vblank = g_main_time_last_frame_target_vblank.value;
		long send_interval = NONE;
		bool use_budget = (connection->callback || has_voice) && !host_keepalive;
		bool channel_active = SEND_LIMITS(self, channel_index)->active;
		bool needs_padding = false;
		real packet_rate = k_immediate_packet_rate;
		long bits_per_second = NONE;
		long burst_limit = NONE;

		// An active channel is one whose bandwidth is being measured. It pads its packets if the simulation uses
		// the connection. During the trial of a higher limit (a probe), a wanted channel pads them too and keeps
		// to its budget, so the trial shows what the connection can carry even when there is little to send.
		// A channel is wanted if a session or the simulation trusts the machine, or if voice goes there.
		if (channel_active && !host_keepalive)
		{
			if (SEND_LIMITS(self, channel_index)->wanted &&
				SEND_LIMITS(self, channel_index)->probe_state == _network_observer_probe_trial)
			{
				needs_padding = true;
				use_budget = true;
			}
			else if (SEND_LIMITS(self, channel_index)->has_callback)
				needs_padding = true;
		}

		// Use the channel rate, its shared rate or the rate for voice alone.
		if (!host_keepalive)
		{
			if (use_budget)
			{
				if (channel_active)
					packet_rate = SEND_LIMITS(self, channel_index)->rate;
				else if (connection->callback)
					packet_rate = SEND_LIMITS(self, channel_index)->shared_rate;
				else
					packet_rate = g_network_configuration.observer.voice_packet_rate;
			}
			else if (!ordinary)
				packet_rate = priority ? k_priority_packets_per_second : 0.0f;
		}

		// Each numbered packet uses a slot until the peer acknowledges it or a newer packet.
		// Below the free slot threshold, the window caps positive rates and replaces both an
		// immediate send and a zero rate. A packet can then go out even if no client asks for one.
		if (connection->state == _link_connection_state_established && !host_keepalive)
		{
			long window_size = 0;
			if (connection->flags & _link_connection_acknowledgement_stream_flag)
				window_size = k_sent_packet_window_size;
			long free_slots = link_connection_get_reliable_window(connection);
			real window_ratio = (real)free_slots /
				((real)window_size * self->configuration->reliable_window_threshold);
			if (window_ratio < 1.0f)
			{
				real interval_seconds = self->configuration->minimum_pacing_time +
					(1.0f - window_ratio) * (self->configuration->maximum_pacing_time -
					self->configuration->minimum_pacing_time);
				if (!(packet_rate > 0.0f && 1.0f / interval_seconds > packet_rate))
					packet_rate = 1.0f / interval_seconds;
			}
		}

		// A budget limits both the send rate and the bytes awaiting acknowledgement. Only a reliable packet
		// gets a sequence number, so only its bytes count toward the second limit.
		if (use_budget)
		{
			bits_per_second = channel_active ?
				SEND_LIMITS(self, channel_index)->budget : SEND_LIMITS(self, channel_index)->shared_budget;
			burst_limit = channel_active ?
				SEND_LIMITS(self, channel_index)->burst : SEND_LIMITS(self, channel_index)->shared_burst;
			reliable = true;
		}

		// Restart the clock if the refresh count went backwards.
		long elapsed_vblanks = g_main_time_last_frame_target_vblank.low - (long)send_clock->vblank_count;
		long refresh_rate = g_video_refresh_rate;
		if (refresh_rate <= 0)
			refresh_rate = k_default_video_refresh_rate;
		if (elapsed_vblanks < 0)
		{
			send_clock->vblank_count = g_main_time_last_frame_target_vblank.value;
			send_clock->time = now;
			elapsed_vblanks = 0;
		}

		bool can_send = true;
		// A negative rate allows an immediate send. Zero suppresses the packet.
		if (packet_rate > 0.0f)
		{
			send_interval = real_to_long((real)refresh_rate / packet_rate);
			can_send = elapsed_vblanks >= send_interval;
		}
		else if (packet_rate == 0.0f)
			can_send = false;

		// Convert the budget earned since the last advance of the send clock to bytes.
		if (can_send && bits_per_second >= 0)
		{
			packet_bytes = (elapsed_vblanks * bits_per_second / refresh_rate) / k_stream_bits_per_byte;
			// The budget must cover the packet itself and a payload worth sending.
			payload_bytes = packet_bytes - k_vdp_overhead_bytes;
			if (payload_bytes < k_minimum_payload_bytes)
				can_send = false;
		}

		// Advance the clock before testing the burst limit, even if the packet has to wait.
		if (can_send)
		{
			if (send_interval >= 0)
			{
				send_clock->time = now;
				send_clock->vblank_count += send_interval;
				// Skipping missed intervals prevents a burst of late packets.
				if (send_clock->is_behind(send_interval, current_vblank))
					send_clock->vblank_count = current_vblank;
			}
			send = true;
			if (needs_padding)
				pad_packet = true;

			// Leave room for reliable packets still in flight.
			if (burst_limit >= 0 && packet_bytes >= 0)
			{
				long pending_bytes = link_connection_get_reliable_bytes(connection);
				long pending_packets = link_connection_get_reliable_pending(connection);
				if (pending_packets > 0 && pending_bytes + packet_bytes > burst_limit)
				{
					long burst_remaining = burst_limit - pending_bytes;
					long headroom = burst_remaining - k_vdp_overhead_bytes;
					// The room left under the burst limit must cover the average size of a pending packet.
					// Packets acknowledged ahead of a gap still count until the gap closes.
					if (burst_remaining < pending_bytes / pending_packets)
						send = false;
					else if (headroom < k_minimum_payload_bytes)
						send = false;
					else
						payload_bytes = headroom;
					if (SEND_LIMITS(self, channel_index)->active)
						SEND_LIMITS(self, channel_index)->burst_limited = true;
				}
			}

			// Write voice first so the stream gets the remaining space.
			if (send)
			{
				long voice_bytes;
				if (has_voice)
				{
					real voice_share = 1.0f;
					// With a byte budget, ordinary data limits the share available to voice.
					// The default shares are 25% for an active callback, 50% for an
					// inactive callback and 75% for a connection without a callback.
					// A callback is active on the machine that runs the authoritative simulation.
					if (ordinary)
					{
						if (connection->callback)
						{
							if (link_connection_has_active_callback(connection))
								voice_share = self->configuration->active_callback_voice_share;
							else
								voice_share = self->configuration->inactive_callback_voice_share;
						}
						else
							voice_share = self->configuration->standalone_voice_share;
					}
					long voice_limit = payload_bytes >= 0 ?
						real_to_long((real)payload_bytes * voice_share) : k_packet_voice_buffer_bytes;
					if (voice_limit > voice_capacity)
						voice_limit = voice_capacity;
					if (SEND_LIMITS(self, channel_index)->active && voice_limit < voice_needed)
						SEND_LIMITS(self, channel_index)->budget_limited = true;
					voice_bytes = network_observer_channel_write_voice(channel_index, voice_limit, (byte *)voice_data);
				}
				else
					voice_bytes = 0;

				long stream_bytes;
				if (payload_bytes >= 0)
				{
					// The stream keeps its minimum even if voice uses the whole payload budget.
					stream_bytes = payload_bytes - voice_bytes;
					if (stream_bytes <= k_minimum_payload_bytes)
						stream_bytes = k_minimum_payload_bytes;
				}
				else
					stream_bytes = k_packet_payload_buffer_bytes;

				// The stream takes what the voice leaves, rounded down to a multiple of eight.
				long stream_limit = k_packet_payload_bytes - voice_bytes;
				stream_limit -= stream_limit % k_stream_alignment_bytes;
				if (stream_limit >= 0)
				{
					if (stream_bytes > k_stream_alignment_bytes)
						stream_bytes -= stream_bytes % k_stream_alignment_bytes;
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
