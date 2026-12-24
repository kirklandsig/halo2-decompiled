#ifndef NETWORK_CONFIGURATION_RECORDS_H
#define NETWORK_CONFIGURATION_RECORDS_H

#include "base_definitions.h"
#include <wchar.h>

// The network configuration (retail 0x4ce040, 0x1730 bytes): the tuning values of the
// network session, the simulation and the bandwidth controller. network_configuration_set_defaults
// fills it in; it can be replaced by a .dat configuration file (the wide string in
// src/network_tuning_defaults.cpp), downloaded from Xbox Live title storage through the online file g_network_configuration_online_file. The field names give their offsets.

struct s_connection_config
{
	long retry_interval;
	long retry_count;
	long connect_timeout;
	long establish_timeout;
};

struct s_network_configuration_levels
{
	long base;
	long values[17];
};

struct s_network_configuration_entry_d20
{
	real fixed_priority;
	long send_timeout;
	real maximum_distance;
	real realc;
	real maximum_priority;
};

/* The handler passes the 32 bits at +8 as an integer argument. */
struct s_simulation_event_configuration
{
	real fixed_priority;
	long unknown04;
	long maximum_distance;
	real minimum_priority;
	real maximum_priority;
};

typedef char assert_network_event_record_size[(sizeof(s_network_configuration_entry_d20) == 0x14 &&
	sizeof(s_simulation_event_configuration) == 0x14) ? 1 : -1];

struct s_network_configuration_entry_f28
{
	real fixed_creation_priority;
	real creation_maximum_distance;
	real minimum_creation_priority;
	real realc;
	byte unknown10[0x4];
	real update_maximum_distance;
	real low_relevance_threshold;
	real high_relevance_threshold;
	long minimum_update_time;
	long maximum_update_time;
	real minimum_early_priority;
	real maximum_early_priority;
	long stale_update_time;
	real minimum_due_priority;
	real maximum_due_priority;
	real stale_update_priority;
	real observer_unit_priority;
	real death_update_priority;
	real driven_vehicle_bonus;
};

/* Entity readers use the weight, the maximum distance and the update block at +0x10. */
struct s_creation_weight
{
	real weight;
	real maximum_distance;
	byte unknown08[8];
	byte update[0x3c];
};

typedef char assert_creation_weight_size[(sizeof(s_network_configuration_entry_f28) == 0x4c &&
	sizeof(s_creation_weight) == 0x4c) ? 1 : -1];

struct s_network_configuration
{
	byte unknown0[0x10];
	real sample_trim_fraction;
	long minimum_sample_count;
	long bandwidth_reserve;
	long minimum_bandwidth_estimate;
	long minimum_measurement_time;
	real maximum_over_threshold_fraction;
	long probe_grace_count;
	long probe_growth_margin;
	long estimate_growth_step;
	real host_bandwidth_weight;
	real host_latency_scale;
	real host_latency_exponent;
	long player_bandwidth_thresholds[17];
	long host_bandwidth_caps[17];
	long minimum_host_player_count;
	long minimum_host_upload;
	long minimum_host_download;
	long host_bandwidth_margin;
	long search_upload_threshold;
	long search_download_threshold;
	long minimum_relay_upload;
	long minimum_relay_download;
	s_network_configuration_levels levels[2];
	long party_transfer_time;
	long party_departure_time;
	long join_reservation_time;
	long join_target_retry_time;
	long join_cancel_retry_time;
	long join_probe_bandwidth;
	long match_transfer_time;
	long extra_gather_time;
	long base_search_time;
	long extra_search_time;
	long pending_request_count;
	long admission_wait_time;
	long match_departure_time;
	bool is_strict_nat_restricted;
	byte unknown1ad[0x3];
	long strict_nat_search_count;
	byte unknown1b4[0x4];
	long maximum_search_result_count;
	long value1bc;
	long latency_scores[10];
	long initial_search_score;
	long final_search_score;
	long rewarded_level_gap;
	long equal_level_bonus;
	long level_bonus_baseline;
	long language_scores[9][9];
	long exact_fit_bonus;
	long maximum_scored_session_time;
	double session_age_weight;
	long host_upgrade_bonus;
	long partial_results_wait_time;
	long search_probe_bandwidth;
	long search_probe_expiry_time;
	long missing_player_wait_time;
	long maximum_wait_bonus;
	long request_wait_weight;
	long party_team_bonus;
	long rating_gap_penalty;
	long round_registration_time;
	short win_points[255];
	short loss_points[255];
	long level_thresholds[128];
	char loss_percentages[128];
	char win_percentages[128];
	long loss_adjustments[64];
	long win_adjustments[64];
	long statistics_reread_time;
	long maximum_rating_change;
	long minimum_rating_change;
	long member_properties_update_time;
	long player_add_retry_time;
	long player_remove_retry_time;
	long player_properties_update_time;
	long listing_creation_retry_time;
	long match_listing_update_time;
	long probe_reply_update_time;
	long match_reply_bandwidth;
	long party_reply_bandwidth;
	long gameplay_reply_bandwidth;
	real first_zoom_facing_cosine;
	real realcac;
	real first_zoom_relevance;
	real second_zoom_relevance;
	real control_relevance_distance;
	real realcbc;
	real slow_update_relevance;
	long minimum_control_update_time;
	long maximum_control_update_time;
	real realccc;
	real full_relevance_cosine;
	real minimum_facing_cosine;
	real nearby_relevance_radius;
	long quality_level_count;
	union
	{
		struct
		{
			long best_delay_time;
			long worst_delay_time;
			long best_packet_rate;
			long worst_packet_rate;
			long best_receive_rate;
			long worst_receive_rate;
			long best_loss_percent;
			long worst_loss_percent;
		};
		long quality_ranges[4][2];
	};
	long results_update_time;
	real control_expiry_time;
	long maximum_join_buffer_count;
	long simulation_join_time;
	long state_send_attempt_count;
	long state_send_retry_time;
	long maximum_failed_join_count;
	long client_recovery_time;
	union
	{
		s_network_configuration_entry_d20 simulation_event_settings[26];
		s_simulation_event_configuration event_definitions[26];
	};
	union
	{
		s_network_configuration_entry_f28 simulation_entity_settings[17];
		s_creation_weight creation_weights[17];
	};
	long irrelevant_event_expiry_time;
	real motion_only_priority;
	long control_staleness_time;
	real stale_control_priority;
	real due_control_base;
	real due_control_scale;
	real early_control_base;
	real early_control_scale;
	long join_request_retry_time;
	long join_channel_wait_time;
	long join_state_wait_time;
	long join_abort_retry_time;
	long join_abort_wait_time;
	long member_properties_grace_time;
	long leave_request_wait_time;
	long leave_request_retry_time;
	long host_proposal_wait_time;
	long successor_search_time;
	long host_commit_wait_time;
	long host_transition_time;
	long former_host_notification_time;
	long host_election_time;
	long election_peer_wait_time;
	long election_stability_time;
	long election_resend_time;
	long clock_sync_refresh_time;
	long clock_sync_retry_time;
	long address_attempt_count;
	long address_lookup_time;
	byte unknown14a8[0x1c];
	long connect_attempt_count;
	long initial_connect_time;
	long first_connect_retry_time;
	long second_connect_retry_time;
	byte unknown14d4[0x14];
	long reconnect_attempt_count;
	long initial_reconnect_time;
	long first_reconnect_retry_time;
	long second_reconnect_retry_time;
	long third_reconnect_retry_time;
	byte unknown14fc[0x10];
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
	real full_frame_rate_scale;
	real two_thirds_rate_scale;
	real half_frame_rate_scale;
	real third_frame_rate_scale;
	real quarter_frame_rate_scale;
	real fifth_frame_rate_scale;
	real tenth_frame_rate_scale;
	byte unknown155c[0x24];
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
	union
	{
		struct
		{
			long connection_retry_time;
			long connection_retry_count;
			long handshake_wait_time;
			long establishment_wait_time;
		};
		s_connection_config connection;
	};
	long value16a4;
	long sequence_clock_rate;
	long stale_ack_tolerance;
	long loss_sequence_gap;
	long extra_message_retention_time;
	long rtt_average_shift;
	long rtt_deviation_shift;
	long rtt_deviation_multiplier;
	long minimum_timeout_margin_time;
	long minimum_retransmission_time;
	long initial_minimum_reply_time;
	long initial_average_reply_time;
	long initial_reply_deviation_time;
	long initial_retransmission_time;
	long backoff_increase_time;
	long maximum_backoff_time;
	long backoff_decrease_time;
	real late_message_rtt_multiplier;
	long late_message_padding_time;
	long value16f0;
	real radio_silence_time;
	real maximum_radio_talk_time;
	bool can_restrict_voice_routing;
	byte unknown16fd[0x3];
	long value1700;
	long value1704;
	bool flag1708;
	byte unknown1709[0x3];
	dword betrayal_decay_time;
	dword boot_count_decay_time;
	real betrayal_score_threshold;
	long maximum_prior_boot_count;
	real betrayal_assist_weight;
	long distributed_heap_size;
	long single_connection_heap_size;
	long team_cache_expiry_time;
	long clan_member_refresh_time;
};

typedef char assert_network_configuration_size[(sizeof(s_network_configuration) == 0x1730) ? 1 : -1];

// an online file: a buffer that can be refreshed from Xbox Live title storage
struct s_online_file;

struct s_online_file_definition
{
	long unknown0;
	wchar_t const *file_name;
	long unknown8;
	long unknownc;
	bool (__stdcall *initialize_defaults)(s_online_file *file);
	long unknown14;
	long unknown18;
};

struct s_online_file
{
	s_online_file_definition const *definition;
	union
	{
		struct
		{
			byte flags;
			byte unknown5[3];
		};
		struct
		{
			word request_flags;
			word field_6;
		};
	};
	long unknown8;
	long unknownc;
	long unknown10;
	long unknown14;
	long unknown18;
	long unknown1c;
	long unknown20;
	void *buffer;
	long buffer_size;
	long unknown2c;
};

extern s_network_configuration g_network_tuning_configuration;
#define g_network_configuration g_network_tuning_configuration
extern s_online_file g_network_configuration_online_file;

/* The event senders read the timeout at +4 in each 0x14-byte entry. */
#define g_simulation_event_damage_aftermath_timeout (g_network_configuration.simulation_event_settings[0].send_timeout)
#define g_simulation_event_section_damage_timeout (g_network_configuration.simulation_event_settings[1].send_timeout)
#define g_simulation_event_surface_damage_timeout (g_network_configuration.simulation_event_settings[2].send_timeout)
#define g_simulation_event_projectile_attached_timeout (g_network_configuration.simulation_event_settings[3].send_timeout)
#define g_simulation_event_projectile_effect_timeout (g_network_configuration.simulation_event_settings[4].send_timeout)
#define g_simulation_event_projectile_impact_timeout (g_network_configuration.simulation_event_settings[5].send_timeout)
#define g_simulation_event_projectile_object_impact_timeout (g_network_configuration.simulation_event_settings[6].send_timeout)
#define g_simulation_event_game_engine_timeout (g_network_configuration.simulation_event_settings[7].send_timeout)
#define g_simulation_event_vehicle_board_timeout (g_network_configuration.simulation_event_settings[8].send_timeout)
#define g_simulation_event_pickup_timeout (g_network_configuration.simulation_event_settings[9].send_timeout)
#define g_simulation_event_weapon_effect_timeout (g_network_configuration.simulation_event_settings[10].send_timeout)
#define g_simulation_event_vehicle_exit_timeout (g_network_configuration.simulation_event_settings[11].send_timeout)
#define g_simulation_event_weapon_fire_timeout (g_network_configuration.simulation_event_settings[12].send_timeout)
#define g_simulation_event_weapon_reload_timeout (g_network_configuration.simulation_event_settings[13].send_timeout)
#define g_simulation_event_grenade_start_timeout (g_network_configuration.simulation_event_settings[14].send_timeout)
#define g_simulation_event_melee_start_timeout (g_network_configuration.simulation_event_settings[15].send_timeout)
#define g_simulation_event_weapon_pickup_timeout (g_network_configuration.simulation_event_settings[16].send_timeout)
#define g_simulation_event_weapon_put_away_timeout (g_network_configuration.simulation_event_settings[17].send_timeout)
#define g_simulation_event_weapon_drop_timeout (g_network_configuration.simulation_event_settings[18].send_timeout)
#define g_simulation_event_vehicle_flip_timeout (g_network_configuration.simulation_event_settings[19].send_timeout)
#define g_simulation_event_vehicle_trick_timeout (g_network_configuration.simulation_event_settings[20].send_timeout)
#define g_simulation_event_device_touch_timeout (g_network_configuration.simulation_event_settings[21].send_timeout)
#define g_simulation_event_grenade_release_timeout (g_network_configuration.simulation_event_settings[22].send_timeout)
#define g_simulation_event_vehicle_entry_timeout (g_network_configuration.simulation_event_settings[24].send_timeout)
#define g_simulation_event_player_boot_timeout (g_network_configuration.simulation_event_settings[25].send_timeout)

void network_configuration_initialize();
void network_configuration_set_defaults();

#endif
