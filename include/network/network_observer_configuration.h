/* The network observer retries lost connections, divides outgoing packets between voice and game data,
   and adjusts each channel's share of the available bandwidth. These are its settings, in that order.
   Each channel, the way to one other machine, has three limits: its budget in bits per second, its burst in
   bytes awaiting acknowledgement and its rate in packets per second. A probe is a trial of a higher limit that
   shows whether the connection can sustain it. A callback is the link that the simulation attaches to a
   channel's connection. It is active on the machine that runs the authoritative simulation. */

#ifndef NETWORK_OBSERVER_CONFIGURATION_H
#define NETWORK_OBSERVER_CONFIGURATION_H

#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	k_maximum_observer_attempts = 8,
	k_maximum_observer_packet_rates = 16
};

/* g_network_configuration.observer holds the settings for all channels. Times are in milliseconds
   except for the two pacing intervals. The defaults set unused_1594 and unused_1608 but nothing reads them.
   The numbers are hexadecimal byte offsets from the start of s_network_configuration. */
struct s_network_observer_configuration
{
	/* Each schedule gives the wait before each attempt. The defaults fill only the named entries. */
	long address_attempt_count;
	union
	{
		long address_delays[k_maximum_observer_attempts];
		struct
		{
			long address_lookup_time;
			long remaining_address_delays[k_maximum_observer_attempts - 1];
		};
	};
	long connect_attempt_count;
	union
	{
		long connect_delays[k_maximum_observer_attempts];
		struct
		{
			long initial_connect_time;
			long first_connect_retry_time;
			long second_connect_retry_time;
			long remaining_connect_delays[k_maximum_observer_attempts - 3];
		};
	};
	long reconnect_attempt_count;
	union
	{
		long reconnect_delays[k_maximum_observer_attempts];
		struct
		{
			long initial_reconnect_time;
			long first_reconnect_retry_time;
			long second_reconnect_retry_time;
			long third_reconnect_retry_time;
			long remaining_reconnect_delays[k_maximum_observer_attempts - 4];
		};
	};
	long closed_channel_retry_time;         /* Wait before trying a closed channel again. */

	/* Only sustained sending makes a silent peer time out. */
	long host_send_idle_time;               /* Send a keepalive after this gap in reliable sends to or from the host. */
	long recent_send_time;                  /* A gap this long restarts the sustained send timer. */
	long reliable_send_recency_time;        /* Missing acknowledgements count only this soon after a reliable send. */
	long acknowledgement_wait_time;        /* After this long without an acknowledgment, the peer counts as unresponsive. */
	long sustained_send_time;
	long receive_silence_time;
	long blocked_channel_wait_time;         /* Give up an unwanted channel after this long with no messages pending. */
	long unused_channel_wait_time;          /* Give up the channel after this long even if messages are still pending. */

	/* Slow down as the fraction of free slots in the reliable window falls below this threshold. */
	real reliable_window_threshold;
	real minimum_pacing_time;               /* Seconds between packets at the threshold. */
	real maximum_pacing_time;               /* Seconds between packets with no free slots. */

	/* Try fractions of the frame rate from fastest to slowest. Fall back to the last if none fits the budget. */
	long packet_rate_count;
	union
	{
		real rates[k_maximum_observer_packet_rates];
		struct
		{
			real full_frame_rate_scale;
			real two_thirds_rate_scale;
			real half_frame_rate_scale;
			real third_frame_rate_scale;
			real quarter_frame_rate_scale;
			real fifth_frame_rate_scale;
			real tenth_frame_rate_scale;
			real remaining_rate_scales[k_maximum_observer_packet_rates - 7];
		};
	};
	long minimum_burst_bytes;               /* Floor for the limit on bytes awaiting acknowledgement. */

	/* Maximum fraction of the payload for voice when ordinary data is waiting too. The connection has an active
	   simulation callback, an inactive one or, for the standalone share, none. */
	real active_callback_voice_share;
	real inactive_callback_voice_share;
	real standalone_voice_share;
	real voice_packet_rate;                 /* Packets per second for voice alone. */
	long unused_1594;

	/* Measure traffic over time and count late or lost packets in a separate window. */
	long traffic_window_time;
	long outcome_sample_count;              /* Packets per channel in each loss and congestion sample. */
	long maximum_sample_span_time;          /* Ignore congestion samples covering a longer span. */
	real late_message_fraction;             /* At this fraction the channel counts as congested. */
	long standard_payload_bytes;            /* Payload per packet assumed to convert between a budget and a packet rate. */
	long callback_payload_bytes;            /* The same for a connection with a simulation callback. */
	real target_frame_fraction;             /* Target packet rate as a fraction of the frame rate. */
	long minimum_observer_bandwidth;        /* Lower bound on the estimate in bits per second. */

	/* With bandwidth control enabled, established channels with a simulation callback split the shared budget
	   equally. A channel uses its share while it has no budget of its own. The shared budget, reserve, steps
	   and margin are in units of 1,024 bits per second. */
	long budget_update_time;
	real congested_channel_fraction;        /* Fraction of sampled channels needed for a cut. */
	long congested_check_count;             /* Consecutive congested checks before a cut. */
	long congestion_reduction_step;
	long budget_reduction_wait_time;
	long uncongested_check_count;           /* Consecutive clear checks before an increase. */
	long maximum_check_count;               /* Both counters stop here. */
	long initial_budget_reserve;
	long minimum_shared_budget;
	long budget_growth_margin;              /* An increase must stay more than this below the ceiling. A cut lowers the
	                                           ceiling to the measured send rate if that is lower. */
	long budget_growth_step;

	/* Sample send and receive rates even when all probe slots are taken. The observer discards the results. */
	bool reads_rates_at_limit;
	byte unknown15e5[0x3];

	/* Channel budgets and their limits are in bits per second. The caps apply to the sum of the budgets. */
	long probe_round_time;
	long minimum_channel_budget;
	long maximum_probe_budget;
	long startup_window_time;
	long initial_channel_budget;
	long unmeasured_budget_cap;
	long measured_budget_cap;               /* Used when the bandwidth estimate is reliable. */
	long startup_channel_floor;             /* Minimum per channel in the combined limit for startup_window_time
	                                           after a bandwidth reset. Count the new channel too. */
	long unused_1608;

	/* Smooth the delay and the interval between acknowledgements. Back off when too many packets are lost. */
	long initial_delay_floor_time;
	long delay_smoothing_shift;             /* Right shift of the difference from the running average. */
	long loss_window_count;                 /* One bit per packet in the loss window. */
	real backoff_loss_fraction;
	/* Multiply the larger of the smoothed round-trip times at the start of backoff and now to get how long backoff
	   lasts before the saved limits return. */
	long backoff_delay_multiplier;
	real backoff_budget_scale;              /* Applies to both the budget and the burst limit. */
	long loss_penalty_increment;            /* Added to the channel's penalty at each backoff. Outside backoff each
	                                           acknowledgement takes off one. */
	long loss_penalty_threshold;            /* Accumulated penalties trigger a further cut. */

	/* Each increase or cut takes a fraction of the current budget, up to the limit in bits per second. */
	long maximum_probe_increment;
	real probe_growth_fraction;
	long maximum_channel_reduction;
	real channel_reduction_fraction;

	/* Measure delivery from the start of each cycle. Only acknowledged bytes count. */
	long bandwidth_cycle_time;
	long probe_readiness_time;              /* Minimum cycle age to start or judge a trial. */
	long rate_measurement_time;             /* Ignore shorter cycles when estimating delivery. */
	/* A channel qualifies if it meets its target packet rate and its budget either holds nothing back or still
	   lets qualifying_receive_rate through. */
	long qualifying_receive_rate;           /* Bits per second required of a budget-limited channel. */
	real qualifying_channel_fraction;       /* Above this share the observer counts the link as unconstrained. */
	long measurement_hold_time;             /* How long the link must stay on one side of that threshold. */
	long bandwidth_smoothing_shift;
	long busiest_channel_margin;            /* The busiest channel shares another's cut only if its rate exceeds
	                                           the other's by more than this many bits per second. */
	long shared_reduction_wait_time;        /* Minimum time between cuts shared by the busiest channel. */

	/* A channel starts with the maximum wait bonus. A larger budget lowers priority. */
	long maximum_probe_count;
	real probe_channel_fraction;            /* Fraction of active channels to try each round. */
	real maximum_probe_priority;
	long probe_priority_gain;               /* Bonus per millisecond since the last chance to probe. Zero by default. */
	real probe_budget_penalty;              /* Priority deducted per bit per second of budget. */

	/* Allow some extra delay during a trial. Repeated failures can cut the budget or raise the baseline. */
	long default_probe_tolerance_time;
	long callback_probe_tolerance_time;
	long callback_reduction_tolerance_time;
	long reduction_failure_count;           /* Cut the budget after this many failures and reset the count. */
	long baseline_failure_count;            /* If reached first, raise the baseline delay from this failure onward. */
	long baseline_delay_step_time;
	long constrained_cycle_count;           /* Cycles at a limit before trying a higher one. */
	long probe_reset_wait_time;
};

CHECK_SIZE(s_network_observer_configuration, 0x1f4);
CHECK_OFFSET(s_network_observer_configuration, address_attempt_count, 0x0);
CHECK_OFFSET(s_network_observer_configuration, address_lookup_time, 0x4);
CHECK_OFFSET(s_network_observer_configuration, connect_attempt_count, 0x24);
CHECK_OFFSET(s_network_observer_configuration, initial_connect_time, 0x28);
CHECK_OFFSET(s_network_observer_configuration, first_connect_retry_time, 0x2c);
CHECK_OFFSET(s_network_observer_configuration, second_connect_retry_time, 0x30);
CHECK_OFFSET(s_network_observer_configuration, reconnect_attempt_count, 0x48);
CHECK_OFFSET(s_network_observer_configuration, initial_reconnect_time, 0x4c);
CHECK_OFFSET(s_network_observer_configuration, first_reconnect_retry_time, 0x50);
CHECK_OFFSET(s_network_observer_configuration, second_reconnect_retry_time, 0x54);
CHECK_OFFSET(s_network_observer_configuration, third_reconnect_retry_time, 0x58);
CHECK_OFFSET(s_network_observer_configuration, closed_channel_retry_time, 0x6c);
CHECK_OFFSET(s_network_observer_configuration, host_send_idle_time, 0x70);
CHECK_OFFSET(s_network_observer_configuration, recent_send_time, 0x74);
CHECK_OFFSET(s_network_observer_configuration, reliable_send_recency_time, 0x78);
CHECK_OFFSET(s_network_observer_configuration, acknowledgement_wait_time, 0x7c);
CHECK_OFFSET(s_network_observer_configuration, sustained_send_time, 0x80);
CHECK_OFFSET(s_network_observer_configuration, receive_silence_time, 0x84);
CHECK_OFFSET(s_network_observer_configuration, blocked_channel_wait_time, 0x88);
CHECK_OFFSET(s_network_observer_configuration, unused_channel_wait_time, 0x8c);
CHECK_OFFSET(s_network_observer_configuration, reliable_window_threshold, 0x90);
CHECK_OFFSET(s_network_observer_configuration, minimum_pacing_time, 0x94);
CHECK_OFFSET(s_network_observer_configuration, maximum_pacing_time, 0x98);
CHECK_OFFSET(s_network_observer_configuration, packet_rate_count, 0x9c);
CHECK_OFFSET(s_network_observer_configuration, full_frame_rate_scale, 0xa0);
CHECK_OFFSET(s_network_observer_configuration, two_thirds_rate_scale, 0xa4);
CHECK_OFFSET(s_network_observer_configuration, half_frame_rate_scale, 0xa8);
CHECK_OFFSET(s_network_observer_configuration, third_frame_rate_scale, 0xac);
CHECK_OFFSET(s_network_observer_configuration, quarter_frame_rate_scale, 0xb0);
CHECK_OFFSET(s_network_observer_configuration, fifth_frame_rate_scale, 0xb4);
CHECK_OFFSET(s_network_observer_configuration, tenth_frame_rate_scale, 0xb8);
CHECK_OFFSET(s_network_observer_configuration, minimum_burst_bytes, 0xe0);
CHECK_OFFSET(s_network_observer_configuration, active_callback_voice_share, 0xe4);
CHECK_OFFSET(s_network_observer_configuration, inactive_callback_voice_share, 0xe8);
CHECK_OFFSET(s_network_observer_configuration, standalone_voice_share, 0xec);
CHECK_OFFSET(s_network_observer_configuration, voice_packet_rate, 0xf0);
CHECK_OFFSET(s_network_observer_configuration, unused_1594, 0xf4);
CHECK_OFFSET(s_network_observer_configuration, traffic_window_time, 0xf8);
CHECK_OFFSET(s_network_observer_configuration, outcome_sample_count, 0xfc);
CHECK_OFFSET(s_network_observer_configuration, maximum_sample_span_time, 0x100);
CHECK_OFFSET(s_network_observer_configuration, late_message_fraction, 0x104);
CHECK_OFFSET(s_network_observer_configuration, standard_payload_bytes, 0x108);
CHECK_OFFSET(s_network_observer_configuration, callback_payload_bytes, 0x10c);
CHECK_OFFSET(s_network_observer_configuration, target_frame_fraction, 0x110);
CHECK_OFFSET(s_network_observer_configuration, minimum_observer_bandwidth, 0x114);
CHECK_OFFSET(s_network_observer_configuration, budget_update_time, 0x118);
CHECK_OFFSET(s_network_observer_configuration, congested_channel_fraction, 0x11c);
CHECK_OFFSET(s_network_observer_configuration, congested_check_count, 0x120);
CHECK_OFFSET(s_network_observer_configuration, congestion_reduction_step, 0x124);
CHECK_OFFSET(s_network_observer_configuration, budget_reduction_wait_time, 0x128);
CHECK_OFFSET(s_network_observer_configuration, uncongested_check_count, 0x12c);
CHECK_OFFSET(s_network_observer_configuration, maximum_check_count, 0x130);
CHECK_OFFSET(s_network_observer_configuration, initial_budget_reserve, 0x134);
CHECK_OFFSET(s_network_observer_configuration, minimum_shared_budget, 0x138);
CHECK_OFFSET(s_network_observer_configuration, budget_growth_margin, 0x13c);
CHECK_OFFSET(s_network_observer_configuration, budget_growth_step, 0x140);
CHECK_OFFSET(s_network_observer_configuration, reads_rates_at_limit, 0x144);
CHECK_OFFSET(s_network_observer_configuration, probe_round_time, 0x148);
CHECK_OFFSET(s_network_observer_configuration, minimum_channel_budget, 0x14c);
CHECK_OFFSET(s_network_observer_configuration, maximum_probe_budget, 0x150);
CHECK_OFFSET(s_network_observer_configuration, startup_window_time, 0x154);
CHECK_OFFSET(s_network_observer_configuration, initial_channel_budget, 0x158);
CHECK_OFFSET(s_network_observer_configuration, unmeasured_budget_cap, 0x15c);
CHECK_OFFSET(s_network_observer_configuration, measured_budget_cap, 0x160);
CHECK_OFFSET(s_network_observer_configuration, startup_channel_floor, 0x164);
CHECK_OFFSET(s_network_observer_configuration, unused_1608, 0x168);
CHECK_OFFSET(s_network_observer_configuration, initial_delay_floor_time, 0x16c);
CHECK_OFFSET(s_network_observer_configuration, delay_smoothing_shift, 0x170);
CHECK_OFFSET(s_network_observer_configuration, loss_window_count, 0x174);
CHECK_OFFSET(s_network_observer_configuration, backoff_loss_fraction, 0x178);
CHECK_OFFSET(s_network_observer_configuration, backoff_delay_multiplier, 0x17c);
CHECK_OFFSET(s_network_observer_configuration, backoff_budget_scale, 0x180);
CHECK_OFFSET(s_network_observer_configuration, loss_penalty_increment, 0x184);
CHECK_OFFSET(s_network_observer_configuration, loss_penalty_threshold, 0x188);
CHECK_OFFSET(s_network_observer_configuration, maximum_probe_increment, 0x18c);
CHECK_OFFSET(s_network_observer_configuration, probe_growth_fraction, 0x190);
CHECK_OFFSET(s_network_observer_configuration, maximum_channel_reduction, 0x194);
CHECK_OFFSET(s_network_observer_configuration, channel_reduction_fraction, 0x198);
CHECK_OFFSET(s_network_observer_configuration, bandwidth_cycle_time, 0x19c);
CHECK_OFFSET(s_network_observer_configuration, probe_readiness_time, 0x1a0);
CHECK_OFFSET(s_network_observer_configuration, rate_measurement_time, 0x1a4);
CHECK_OFFSET(s_network_observer_configuration, qualifying_receive_rate, 0x1a8);
CHECK_OFFSET(s_network_observer_configuration, qualifying_channel_fraction, 0x1ac);
CHECK_OFFSET(s_network_observer_configuration, measurement_hold_time, 0x1b0);
CHECK_OFFSET(s_network_observer_configuration, bandwidth_smoothing_shift, 0x1b4);
CHECK_OFFSET(s_network_observer_configuration, busiest_channel_margin, 0x1b8);
CHECK_OFFSET(s_network_observer_configuration, shared_reduction_wait_time, 0x1bc);
CHECK_OFFSET(s_network_observer_configuration, maximum_probe_count, 0x1c0);
CHECK_OFFSET(s_network_observer_configuration, probe_channel_fraction, 0x1c4);
CHECK_OFFSET(s_network_observer_configuration, maximum_probe_priority, 0x1c8);
CHECK_OFFSET(s_network_observer_configuration, probe_priority_gain, 0x1cc);
CHECK_OFFSET(s_network_observer_configuration, probe_budget_penalty, 0x1d0);
CHECK_OFFSET(s_network_observer_configuration, default_probe_tolerance_time, 0x1d4);
CHECK_OFFSET(s_network_observer_configuration, callback_probe_tolerance_time, 0x1d8);
CHECK_OFFSET(s_network_observer_configuration, callback_reduction_tolerance_time, 0x1dc);
CHECK_OFFSET(s_network_observer_configuration, reduction_failure_count, 0x1e0);
CHECK_OFFSET(s_network_observer_configuration, baseline_failure_count, 0x1e4);
CHECK_OFFSET(s_network_observer_configuration, baseline_delay_step_time, 0x1e8);
CHECK_OFFSET(s_network_observer_configuration, constrained_cycle_count, 0x1ec);
CHECK_OFFSET(s_network_observer_configuration, probe_reset_wait_time, 0x1f0);
CHECK_OFFSET(s_network_observer_configuration, address_delays, 0x4);
CHECK_OFFSET(s_network_observer_configuration, connect_delays, 0x28);
CHECK_OFFSET(s_network_observer_configuration, reconnect_delays, 0x4c);
CHECK_OFFSET(s_network_observer_configuration, rates, 0xa0);

#endif
