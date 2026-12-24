// @flags /O2 /Ob1 /arch:SSE /Gr
#include "base_definitions.h"
#include "network_configuration_records.h"
#include "session_channel_observer.h"
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"

extern short g_video_refresh_rate;
extern s_connection_counter g_main_time_last_frame_vblank_count;

bool network_observer_channel_has_host(s_network_observer *arg_0, long arg_1);
bool network_observer_channel_has_voice(long arg_0, bool arg_1, long *arg_2);
long __stdcall network_observer_channel_write_voice(long arg_0, long arg_1, byte *arg_2);
long link_connection_get_reliable_window(s_link_connection *arg_0);
long link_connection_get_reliable_bytes(s_link_connection *arg_0);
long link_connection_get_reliable_pending(s_link_connection *arg_0);
bool link_connection_owner_active(s_link_connection *arg_0);

struct s_channel_send_clock
{
	long field_470;
	byte field_474[4];
	__int64 field_478;
	inline bool is_behind(long step, __int64 limit) const { return field_478 + step <= limit; }
};

struct s_channel_send_limits_view
{
	byte field_0[0x470];
	s_channel_send_clock counter;
	long field_480;
	real field_484;
	long field_488;
	bool field_48c;
	bool field_48d;
	bool field_48e;
	byte field_48f[5];
	long field_494;
	long field_498;
	real field_49c;
	bool field_4a0;
	bool field_4a1;
	bool field_4a2;
	byte field_4a3[0x4dc - 0x4a3];
	long field_4dc;
};

static __forceinline long nearest_long_from_real(real arg_0)
{
	long local_0;
	__asm
	{
		fld arg_0
		fistp local_0
	}
	return local_0;
}

static __forceinline long network_observer_channel_from_connection(s_network_observer *arg_0, long arg_1)
{
	long local_0 = NONE;
	for (long local_1 = 0; local_1 < MAXIMUM_OBSERVER_CHANNELS; local_1++)
	{
		s_network_observer_channel *local_2 = &arg_0->channels[local_1];
		if (local_2->state && local_2->connection_index == arg_1)
		{
			local_0 = local_1;
			break;
		}
	}
	return local_0;
}

// @retail 0x75fc0
bool s_network_observer::connection_v05(long arg_1,
	bool arg_2, bool arg_3, bool arg_4, bool *arg_5, bool *arg_6,
	long *arg_7, long *arg_8, long arg_9, byte *arg_10)
{
	s_network_observer *arg_0 = this;
	long local_0 = network_observer_channel_from_connection(arg_0, arg_1);
	bool local_2 = false;
	if (local_0 != NONE)
	{
		s_link_connection *local_3 = link_connection_get(arg_1);
		long local_26 = NONE;
		long local_6 = NONE;
		s_channel_send_clock *counter = &((s_channel_send_limits_view *)&arg_0->channels[local_0])->counter;
		bool local_7 = false;
		bool local_8 = false;
		if (network_observer_channel_has_host(arg_0, local_0))
		{
			arg_3 = true;
			arg_4 = true;
			local_8 = true;
		}
		long local_9;
		bool local_10 = network_observer_channel_has_voice(local_0, false, &local_9);
		long local_11 = time_now();
		__int64 counter_snapshot = *(__int64 *)&g_main_time_last_frame_vblank_count;
		long local_13 = NONE;
		bool local_14 = (local_3->callback || local_10) && !local_8;
		bool local_15 = ((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_48c;
		bool local_16 = false;
		real local_17 = -1.0f;
		long local_18 = NONE;
		long local_5 = NONE;
		if (local_15 && !local_8)
		{
			if (((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_48d && ((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_4dc == 2)
			{
				local_16 = true;
				local_14 = true;
			}
			else if (((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_48e)
				local_16 = true;
		}
		if (!local_8)
		{
			if (local_14)
			{
				if (local_15)
					local_17 = ((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_49c;
				else if (local_3->callback)
					local_17 = ((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_484;
				else
					local_17 = g_network_configuration.real1590;
			}
			else if (!arg_2)
				local_17 = arg_3 ? 4.0f : 0.0f;
		}
		if (local_3->state == 5 && !local_8)
		{
			long local_19 = 0;
			if (local_3->flags & 8)
				local_19 = 128;
			long local_20 = link_connection_get_reliable_window(local_3);
			real local_21 = (real)local_20 /
				((real)local_19 * *(real *)((byte *)arg_0->configuration + 0x90));
			if (local_21 < 1.0f)
			{
				real local_22 = *(real *)((byte *)arg_0->configuration + 0x94) +
					(1.0f - local_21) * (*(real *)((byte *)arg_0->configuration + 0x98) -
					*(real *)((byte *)arg_0->configuration + 0x94));
				if (!(local_17 > 0.0f && 1.0f / local_22 > local_17))
					local_17 = 1.0f / local_22;
			}
		}
		if (local_14)
		{
			local_18 = local_15 ? ((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_494 : ((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_480;
			local_5 = local_15 ? ((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_498 : ((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_488;
			arg_4 = true;
		}
		long local_23 = g_main_time_last_frame_vblank_count.low - (long)counter->field_478;
		long local_24 = g_video_refresh_rate;
		if (local_24 <= 0)
			local_24 = 60;
		if (local_23 < 0)
		{
			counter->field_478 = *(__int64 *)&g_main_time_last_frame_vblank_count;
			counter->field_470 = local_11;
			local_23 = 0;
		}
		bool can_send = true;
		if (local_17 > 0.0f)
		{
			local_13 = nearest_long_from_real((real)local_24 / local_17);
			can_send = local_23 >= local_13;
		}
		else if (local_17 == 0.0f)
			can_send = false;
		if (can_send && local_18 >= 0)
		{
			local_26 = (local_23 * local_18 / local_24) / 8;
			local_6 = local_26 - 45;
			if (local_6 < 48)
				can_send = false;
		}
		if (can_send)
		{
			if (local_13 >= 0)
			{
				counter->field_470 = local_11;
				counter->field_478 += local_13;
				if (counter->is_behind(local_13, counter_snapshot))
					counter->field_478 = counter_snapshot;
			}
			local_2 = true;
			if (local_16)
				local_7 = true;
			if (local_5 >= 0 && local_26 >= 0)
			{
				long local_27 = link_connection_get_reliable_bytes(local_3);
				long local_28 = link_connection_get_reliable_pending(local_3);
				if (local_28 > 0 && local_27 + local_26 > local_5)
				{
					long local_29 = local_5 - local_27;
					long headroom = local_29 - 45;
					if (local_29 < local_27 / local_28)
						local_2 = false;
					else if (headroom < 48)
						local_2 = false;
					else
						local_6 = headroom;
					if (((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_48c)
						((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_4a2 = true;
				}
			}
			if (local_2)
			{
				long local_30;
				if (local_10)
				{
					real local_31 = 1.0f;
					if (arg_2)
					{
						if (local_3->callback)
						{
							if (link_connection_owner_active(local_3))
								local_31 = *(real *)((byte *)arg_0->configuration + 0xe4);
							else
								local_31 = *(real *)((byte *)arg_0->configuration + 0xe8);
						}
						else
							local_31 = *(real *)((byte *)arg_0->configuration + 0xec);
					}
					long local_32 = local_6 >= 0 ? nearest_long_from_real((real)local_6 * local_31) : 512;
					if (local_32 > arg_9)
						local_32 = arg_9;
					if (((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_48c && local_32 < local_9)
						((s_channel_send_limits_view *)&arg_0->channels[local_0])->field_4a1 = true;
					local_30 = network_observer_channel_write_voice(local_0, local_32, arg_10);
				}
				else
					local_30 = 0;
				long local_33;
				if (local_6 >= 0)
				{
					local_33 = local_6 - local_30;
					if (local_33 <= 48)
						local_33 = 48;
				}
				else
					local_33 = 0x600;
				long local_34 = 0x516 - local_30;
				local_34 -= local_34 % 8;
				if (local_34 >= 0)
				{
					if (local_33 > 8)
						local_33 -= local_33 % 8;
					if (local_33 > local_34)
						local_33 = local_34;
					*arg_7 = local_33;
					*arg_8 = local_30;
					*arg_5 = arg_4;
					*arg_6 = local_7;
				}
				else
					local_2 = false;
			}
		}
	}
	return local_2;
}
