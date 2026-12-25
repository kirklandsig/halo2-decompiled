#ifndef NETWORK_OBSERVER_CONFIGURATION_H
#define NETWORK_OBSERVER_CONFIGURATION_H

#include "base_definitions.h"
#include <stddef.h>

/* These settings start at offset 0x14a0 in g_network_configuration.
   Timeouts are in milliseconds. The rates are fractions of the frame rate. */
struct s_network_observer_configuration
{
	long address_attempt_count;
	union
	{
		long address_delays[8];
		struct
		{
			long address_lookup_time;
			byte unknown14a8[0x1c];
		};
	};
	long connect_attempt_count;
	union
	{
		long connect_delays[8];
		struct
		{
			long initial_connect_time;
			long first_connect_retry_time;
			long second_connect_retry_time;
			byte unknown14d4[0x14];
		};
	};
	long reconnect_attempt_count;
	union
	{
		long reconnect_delays[8];
		struct
		{
			long initial_reconnect_time;
			long first_reconnect_retry_time;
			long second_reconnect_retry_time;
			long third_reconnect_retry_time;
			byte unknown14fc[0x10];
		};
	};
	long closed_channel_retry_time;
	long host_send_idle_time;
	long recent_send_time;
	long reliable_send_recency_time;
	long acknowledgement_wait_time;
	long sustained_send_time;
	long receive_silence_time;
	long blocked_channel_wait_time;
	long unused_channel_wait_time;
	real reliable_window_threshold;
	real minimum_pacing_time;
	real maximum_pacing_time;
	long packet_rate_count;
	union
	{
		real rates[16];
		struct
		{
			real full_frame_rate_scale;
			real two_thirds_rate_scale;
			real half_frame_rate_scale;
			real third_frame_rate_scale;
			real quarter_frame_rate_scale;
			real fifth_frame_rate_scale;
			real tenth_frame_rate_scale;
			byte unknown155c[0x24];
		};
	};
	long minimum_burst_bytes;
	real active_callback_voice_share;
	real inactive_callback_voice_share;
	real standalone_voice_share;
	real voice_packet_rate;
	long value1594;
	long traffic_window_time;
	long outcome_sample_count;
	long maximum_sample_span_time;
	real late_message_fraction;
	long standard_payload_bytes;
	long callback_payload_bytes;
	real target_frame_fraction;
	long minimum_observer_bandwidth;
	long budget_update_time;
	real congested_channel_fraction;
	long congested_check_count;
	long congestion_reduction_step;
	long budget_reduction_wait_time;
	long uncongested_check_count;
	long maximum_check_count;
	long initial_budget_reserve;
	long minimum_shared_budget;
	long budget_growth_margin;
	long budget_growth_step;
	bool reads_rates_at_limit;
	byte unknown15e5[0x3];
	long probe_round_time;
	long minimum_channel_budget;
	long maximum_probe_budget;
	long startup_window_time;
	long initial_channel_budget;
	long unmeasured_budget_cap;
	long measured_budget_cap;
	long startup_channel_floor;
	long value1608;
	long initial_delay_floor_time;
	long delay_smoothing_shift;
	long loss_window_count;
	real backoff_loss_fraction;
	long backoff_delay_multiplier;
	real backoff_budget_scale;
	long loss_penalty_increment;
	long loss_penalty_threshold;
	long maximum_probe_increment;
	real probe_growth_fraction;
	long maximum_channel_reduction;
	real channel_reduction_fraction;
	long bandwidth_cycle_time;
	long probe_readiness_time;
	long rate_measurement_time;
	long qualifying_receive_rate;
	real qualifying_channel_fraction;
	long measurement_hold_time;
	long bandwidth_smoothing_shift;
	long busiest_channel_margin;
	long shared_reduction_wait_time;
	long maximum_probe_count;
	real probe_channel_fraction;
	real maximum_probe_priority;
	long probe_priority_gain;
	real probe_budget_penalty;
	long default_probe_tolerance_time;
	long callback_probe_tolerance_time;
	long callback_reduction_tolerance_time;
	long reduction_failure_count;
	long baseline_failure_count;
	long baseline_delay_step_time;
	long constrained_cycle_count;
	long probe_reset_wait_time;
};

typedef char assert_network_observer_configuration_size[(sizeof(s_network_observer_configuration) == 0x1f4) ? 1 : -1];
typedef char assert_network_observer_configuration_address_attempt_count[(offsetof(s_network_observer_configuration, address_attempt_count) == 0x0) ? 1 : -1];
typedef char assert_network_observer_configuration_address_lookup_time[(offsetof(s_network_observer_configuration, address_lookup_time) == 0x4) ? 1 : -1];
typedef char assert_network_observer_configuration_connect_attempt_count[(offsetof(s_network_observer_configuration, connect_attempt_count) == 0x24) ? 1 : -1];
typedef char assert_network_observer_configuration_initial_connect_time[(offsetof(s_network_observer_configuration, initial_connect_time) == 0x28) ? 1 : -1];
typedef char assert_network_observer_configuration_first_connect_retry_time[(offsetof(s_network_observer_configuration, first_connect_retry_time) == 0x2c) ? 1 : -1];
typedef char assert_network_observer_configuration_second_connect_retry_time[(offsetof(s_network_observer_configuration, second_connect_retry_time) == 0x30) ? 1 : -1];
typedef char assert_network_observer_configuration_reconnect_attempt_count[(offsetof(s_network_observer_configuration, reconnect_attempt_count) == 0x48) ? 1 : -1];
typedef char assert_network_observer_configuration_initial_reconnect_time[(offsetof(s_network_observer_configuration, initial_reconnect_time) == 0x4c) ? 1 : -1];
typedef char assert_network_observer_configuration_first_reconnect_retry_time[(offsetof(s_network_observer_configuration, first_reconnect_retry_time) == 0x50) ? 1 : -1];
typedef char assert_network_observer_configuration_second_reconnect_retry_time[(offsetof(s_network_observer_configuration, second_reconnect_retry_time) == 0x54) ? 1 : -1];
typedef char assert_network_observer_configuration_third_reconnect_retry_time[(offsetof(s_network_observer_configuration, third_reconnect_retry_time) == 0x58) ? 1 : -1];
typedef char assert_network_observer_configuration_closed_channel_retry_time[(offsetof(s_network_observer_configuration, closed_channel_retry_time) == 0x6c) ? 1 : -1];
typedef char assert_network_observer_configuration_host_send_idle_time[(offsetof(s_network_observer_configuration, host_send_idle_time) == 0x70) ? 1 : -1];
typedef char assert_network_observer_configuration_recent_send_time[(offsetof(s_network_observer_configuration, recent_send_time) == 0x74) ? 1 : -1];
typedef char assert_network_observer_configuration_reliable_send_recency_time[(offsetof(s_network_observer_configuration, reliable_send_recency_time) == 0x78) ? 1 : -1];
typedef char assert_network_observer_configuration_acknowledgement_wait_time[(offsetof(s_network_observer_configuration, acknowledgement_wait_time) == 0x7c) ? 1 : -1];
typedef char assert_network_observer_configuration_sustained_send_time[(offsetof(s_network_observer_configuration, sustained_send_time) == 0x80) ? 1 : -1];
typedef char assert_network_observer_configuration_receive_silence_time[(offsetof(s_network_observer_configuration, receive_silence_time) == 0x84) ? 1 : -1];
typedef char assert_network_observer_configuration_blocked_channel_wait_time[(offsetof(s_network_observer_configuration, blocked_channel_wait_time) == 0x88) ? 1 : -1];
typedef char assert_network_observer_configuration_unused_channel_wait_time[(offsetof(s_network_observer_configuration, unused_channel_wait_time) == 0x8c) ? 1 : -1];
typedef char assert_network_observer_configuration_reliable_window_threshold[(offsetof(s_network_observer_configuration, reliable_window_threshold) == 0x90) ? 1 : -1];
typedef char assert_network_observer_configuration_minimum_pacing_time[(offsetof(s_network_observer_configuration, minimum_pacing_time) == 0x94) ? 1 : -1];
typedef char assert_network_observer_configuration_maximum_pacing_time[(offsetof(s_network_observer_configuration, maximum_pacing_time) == 0x98) ? 1 : -1];
typedef char assert_network_observer_configuration_packet_rate_count[(offsetof(s_network_observer_configuration, packet_rate_count) == 0x9c) ? 1 : -1];
typedef char assert_network_observer_configuration_full_frame_rate_scale[(offsetof(s_network_observer_configuration, full_frame_rate_scale) == 0xa0) ? 1 : -1];
typedef char assert_network_observer_configuration_two_thirds_rate_scale[(offsetof(s_network_observer_configuration, two_thirds_rate_scale) == 0xa4) ? 1 : -1];
typedef char assert_network_observer_configuration_half_frame_rate_scale[(offsetof(s_network_observer_configuration, half_frame_rate_scale) == 0xa8) ? 1 : -1];
typedef char assert_network_observer_configuration_third_frame_rate_scale[(offsetof(s_network_observer_configuration, third_frame_rate_scale) == 0xac) ? 1 : -1];
typedef char assert_network_observer_configuration_quarter_frame_rate_scale[(offsetof(s_network_observer_configuration, quarter_frame_rate_scale) == 0xb0) ? 1 : -1];
typedef char assert_network_observer_configuration_fifth_frame_rate_scale[(offsetof(s_network_observer_configuration, fifth_frame_rate_scale) == 0xb4) ? 1 : -1];
typedef char assert_network_observer_configuration_tenth_frame_rate_scale[(offsetof(s_network_observer_configuration, tenth_frame_rate_scale) == 0xb8) ? 1 : -1];
typedef char assert_network_observer_configuration_minimum_burst_bytes[(offsetof(s_network_observer_configuration, minimum_burst_bytes) == 0xe0) ? 1 : -1];
typedef char assert_network_observer_configuration_active_callback_voice_share[(offsetof(s_network_observer_configuration, active_callback_voice_share) == 0xe4) ? 1 : -1];
typedef char assert_network_observer_configuration_inactive_callback_voice_share[(offsetof(s_network_observer_configuration, inactive_callback_voice_share) == 0xe8) ? 1 : -1];
typedef char assert_network_observer_configuration_standalone_voice_share[(offsetof(s_network_observer_configuration, standalone_voice_share) == 0xec) ? 1 : -1];
typedef char assert_network_observer_configuration_voice_packet_rate[(offsetof(s_network_observer_configuration, voice_packet_rate) == 0xf0) ? 1 : -1];
typedef char assert_network_observer_configuration_value1594[(offsetof(s_network_observer_configuration, value1594) == 0xf4) ? 1 : -1];
typedef char assert_network_observer_configuration_traffic_window_time[(offsetof(s_network_observer_configuration, traffic_window_time) == 0xf8) ? 1 : -1];
typedef char assert_network_observer_configuration_outcome_sample_count[(offsetof(s_network_observer_configuration, outcome_sample_count) == 0xfc) ? 1 : -1];
typedef char assert_network_observer_configuration_maximum_sample_span_time[(offsetof(s_network_observer_configuration, maximum_sample_span_time) == 0x100) ? 1 : -1];
typedef char assert_network_observer_configuration_late_message_fraction[(offsetof(s_network_observer_configuration, late_message_fraction) == 0x104) ? 1 : -1];
typedef char assert_network_observer_configuration_standard_payload_bytes[(offsetof(s_network_observer_configuration, standard_payload_bytes) == 0x108) ? 1 : -1];
typedef char assert_network_observer_configuration_callback_payload_bytes[(offsetof(s_network_observer_configuration, callback_payload_bytes) == 0x10c) ? 1 : -1];
typedef char assert_network_observer_configuration_target_frame_fraction[(offsetof(s_network_observer_configuration, target_frame_fraction) == 0x110) ? 1 : -1];
typedef char assert_network_observer_configuration_minimum_observer_bandwidth[(offsetof(s_network_observer_configuration, minimum_observer_bandwidth) == 0x114) ? 1 : -1];
typedef char assert_network_observer_configuration_budget_update_time[(offsetof(s_network_observer_configuration, budget_update_time) == 0x118) ? 1 : -1];
typedef char assert_network_observer_configuration_congested_channel_fraction[(offsetof(s_network_observer_configuration, congested_channel_fraction) == 0x11c) ? 1 : -1];
typedef char assert_network_observer_configuration_congested_check_count[(offsetof(s_network_observer_configuration, congested_check_count) == 0x120) ? 1 : -1];
typedef char assert_network_observer_configuration_congestion_reduction_step[(offsetof(s_network_observer_configuration, congestion_reduction_step) == 0x124) ? 1 : -1];
typedef char assert_network_observer_configuration_budget_reduction_wait_time[(offsetof(s_network_observer_configuration, budget_reduction_wait_time) == 0x128) ? 1 : -1];
typedef char assert_network_observer_configuration_uncongested_check_count[(offsetof(s_network_observer_configuration, uncongested_check_count) == 0x12c) ? 1 : -1];
typedef char assert_network_observer_configuration_maximum_check_count[(offsetof(s_network_observer_configuration, maximum_check_count) == 0x130) ? 1 : -1];
typedef char assert_network_observer_configuration_initial_budget_reserve[(offsetof(s_network_observer_configuration, initial_budget_reserve) == 0x134) ? 1 : -1];
typedef char assert_network_observer_configuration_minimum_shared_budget[(offsetof(s_network_observer_configuration, minimum_shared_budget) == 0x138) ? 1 : -1];
typedef char assert_network_observer_configuration_budget_growth_margin[(offsetof(s_network_observer_configuration, budget_growth_margin) == 0x13c) ? 1 : -1];
typedef char assert_network_observer_configuration_budget_growth_step[(offsetof(s_network_observer_configuration, budget_growth_step) == 0x140) ? 1 : -1];
typedef char assert_network_observer_configuration_reads_rates_at_limit[(offsetof(s_network_observer_configuration, reads_rates_at_limit) == 0x144) ? 1 : -1];
typedef char assert_network_observer_configuration_probe_round_time[(offsetof(s_network_observer_configuration, probe_round_time) == 0x148) ? 1 : -1];
typedef char assert_network_observer_configuration_minimum_channel_budget[(offsetof(s_network_observer_configuration, minimum_channel_budget) == 0x14c) ? 1 : -1];
typedef char assert_network_observer_configuration_maximum_probe_budget[(offsetof(s_network_observer_configuration, maximum_probe_budget) == 0x150) ? 1 : -1];
typedef char assert_network_observer_configuration_startup_window_time[(offsetof(s_network_observer_configuration, startup_window_time) == 0x154) ? 1 : -1];
typedef char assert_network_observer_configuration_initial_channel_budget[(offsetof(s_network_observer_configuration, initial_channel_budget) == 0x158) ? 1 : -1];
typedef char assert_network_observer_configuration_unmeasured_budget_cap[(offsetof(s_network_observer_configuration, unmeasured_budget_cap) == 0x15c) ? 1 : -1];
typedef char assert_network_observer_configuration_measured_budget_cap[(offsetof(s_network_observer_configuration, measured_budget_cap) == 0x160) ? 1 : -1];
typedef char assert_network_observer_configuration_startup_channel_floor[(offsetof(s_network_observer_configuration, startup_channel_floor) == 0x164) ? 1 : -1];
typedef char assert_network_observer_configuration_value1608[(offsetof(s_network_observer_configuration, value1608) == 0x168) ? 1 : -1];
typedef char assert_network_observer_configuration_initial_delay_floor_time[(offsetof(s_network_observer_configuration, initial_delay_floor_time) == 0x16c) ? 1 : -1];
typedef char assert_network_observer_configuration_delay_smoothing_shift[(offsetof(s_network_observer_configuration, delay_smoothing_shift) == 0x170) ? 1 : -1];
typedef char assert_network_observer_configuration_loss_window_count[(offsetof(s_network_observer_configuration, loss_window_count) == 0x174) ? 1 : -1];
typedef char assert_network_observer_configuration_backoff_loss_fraction[(offsetof(s_network_observer_configuration, backoff_loss_fraction) == 0x178) ? 1 : -1];
typedef char assert_network_observer_configuration_backoff_delay_multiplier[(offsetof(s_network_observer_configuration, backoff_delay_multiplier) == 0x17c) ? 1 : -1];
typedef char assert_network_observer_configuration_backoff_budget_scale[(offsetof(s_network_observer_configuration, backoff_budget_scale) == 0x180) ? 1 : -1];
typedef char assert_network_observer_configuration_loss_penalty_increment[(offsetof(s_network_observer_configuration, loss_penalty_increment) == 0x184) ? 1 : -1];
typedef char assert_network_observer_configuration_loss_penalty_threshold[(offsetof(s_network_observer_configuration, loss_penalty_threshold) == 0x188) ? 1 : -1];
typedef char assert_network_observer_configuration_maximum_probe_increment[(offsetof(s_network_observer_configuration, maximum_probe_increment) == 0x18c) ? 1 : -1];
typedef char assert_network_observer_configuration_probe_growth_fraction[(offsetof(s_network_observer_configuration, probe_growth_fraction) == 0x190) ? 1 : -1];
typedef char assert_network_observer_configuration_maximum_channel_reduction[(offsetof(s_network_observer_configuration, maximum_channel_reduction) == 0x194) ? 1 : -1];
typedef char assert_network_observer_configuration_channel_reduction_fraction[(offsetof(s_network_observer_configuration, channel_reduction_fraction) == 0x198) ? 1 : -1];
typedef char assert_network_observer_configuration_bandwidth_cycle_time[(offsetof(s_network_observer_configuration, bandwidth_cycle_time) == 0x19c) ? 1 : -1];
typedef char assert_network_observer_configuration_probe_readiness_time[(offsetof(s_network_observer_configuration, probe_readiness_time) == 0x1a0) ? 1 : -1];
typedef char assert_network_observer_configuration_rate_measurement_time[(offsetof(s_network_observer_configuration, rate_measurement_time) == 0x1a4) ? 1 : -1];
typedef char assert_network_observer_configuration_qualifying_receive_rate[(offsetof(s_network_observer_configuration, qualifying_receive_rate) == 0x1a8) ? 1 : -1];
typedef char assert_network_observer_configuration_qualifying_channel_fraction[(offsetof(s_network_observer_configuration, qualifying_channel_fraction) == 0x1ac) ? 1 : -1];
typedef char assert_network_observer_configuration_measurement_hold_time[(offsetof(s_network_observer_configuration, measurement_hold_time) == 0x1b0) ? 1 : -1];
typedef char assert_network_observer_configuration_bandwidth_smoothing_shift[(offsetof(s_network_observer_configuration, bandwidth_smoothing_shift) == 0x1b4) ? 1 : -1];
typedef char assert_network_observer_configuration_busiest_channel_margin[(offsetof(s_network_observer_configuration, busiest_channel_margin) == 0x1b8) ? 1 : -1];
typedef char assert_network_observer_configuration_shared_reduction_wait_time[(offsetof(s_network_observer_configuration, shared_reduction_wait_time) == 0x1bc) ? 1 : -1];
typedef char assert_network_observer_configuration_maximum_probe_count[(offsetof(s_network_observer_configuration, maximum_probe_count) == 0x1c0) ? 1 : -1];
typedef char assert_network_observer_configuration_probe_channel_fraction[(offsetof(s_network_observer_configuration, probe_channel_fraction) == 0x1c4) ? 1 : -1];
typedef char assert_network_observer_configuration_maximum_probe_priority[(offsetof(s_network_observer_configuration, maximum_probe_priority) == 0x1c8) ? 1 : -1];
typedef char assert_network_observer_configuration_probe_priority_gain[(offsetof(s_network_observer_configuration, probe_priority_gain) == 0x1cc) ? 1 : -1];
typedef char assert_network_observer_configuration_probe_budget_penalty[(offsetof(s_network_observer_configuration, probe_budget_penalty) == 0x1d0) ? 1 : -1];
typedef char assert_network_observer_configuration_default_probe_tolerance_time[(offsetof(s_network_observer_configuration, default_probe_tolerance_time) == 0x1d4) ? 1 : -1];
typedef char assert_network_observer_configuration_callback_probe_tolerance_time[(offsetof(s_network_observer_configuration, callback_probe_tolerance_time) == 0x1d8) ? 1 : -1];
typedef char assert_network_observer_configuration_callback_reduction_tolerance_time[(offsetof(s_network_observer_configuration, callback_reduction_tolerance_time) == 0x1dc) ? 1 : -1];
typedef char assert_network_observer_configuration_reduction_failure_count[(offsetof(s_network_observer_configuration, reduction_failure_count) == 0x1e0) ? 1 : -1];
typedef char assert_network_observer_configuration_baseline_failure_count[(offsetof(s_network_observer_configuration, baseline_failure_count) == 0x1e4) ? 1 : -1];
typedef char assert_network_observer_configuration_baseline_delay_step_time[(offsetof(s_network_observer_configuration, baseline_delay_step_time) == 0x1e8) ? 1 : -1];
typedef char assert_network_observer_configuration_constrained_cycle_count[(offsetof(s_network_observer_configuration, constrained_cycle_count) == 0x1ec) ? 1 : -1];
typedef char assert_network_observer_configuration_probe_reset_wait_time[(offsetof(s_network_observer_configuration, probe_reset_wait_time) == 0x1f0) ? 1 : -1];
typedef char assert_network_observer_configuration_address_delays[(offsetof(s_network_observer_configuration, address_delays) == 0x4) ? 1 : -1];
typedef char assert_network_observer_configuration_connect_delays[(offsetof(s_network_observer_configuration, connect_delays) == 0x28) ? 1 : -1];
typedef char assert_network_observer_configuration_reconnect_delays[(offsetof(s_network_observer_configuration, reconnect_delays) == 0x4c) ? 1 : -1];
typedef char assert_network_observer_configuration_rates[(offsetof(s_network_observer_configuration, rates) == 0xa0) ? 1 : -1];

#endif
