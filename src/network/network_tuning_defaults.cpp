// The built-in settings in g_network_configuration govern sessions, matchmaking, simulation,
// bandwidth control and voice chat. The online file network_configuration.dat can replace them.
// Most times are in milliseconds and most bandwidths are in bits per second.
// Start at network_configuration_set_defaults near the end. Two of its parts are functions of their own:
// network_configuration_set_simulation_defaults and network_configuration_set_observer_defaults.
// The simulation part calls the first three functions, which set the priorities of events and entities.
// The end of the file describes the online file and the request that downloads it.
#include "simulation_types.h"
#include "base_definitions.h"
#include "network_session_records.h"
#include "network_configuration_records.h"
#include "pending_messages.h"
#include "x87_round.h"
#include "online_storage.h"
#include <string.h>

// @flags /O2 /arch:SSE /Gr

s_network_configuration g_network_configuration;

#define EVENT_DEFAULTS g_network_configuration.simulation_event_settings
#define ENTITY_DEFAULTS g_network_configuration.simulation_entity_settings
#define OBSERVER_DEFAULTS g_network_configuration.observer

enum
{
	k_default_event_timeout_ms = 5000,
	k_boot_timeout_ms = 10000,
	k_damage_and_game_event_timeout_ms = 3000,
	k_weapon_fire_timeout_ms = 1500,
	k_weapon_effect_timeout_ms = 1000,
	k_default_update_period_ms = 1000,
	k_unit_and_vehicle_update_period_ms = 800,
	k_projectile_update_period_ms = 500,
	k_minimum_spaced_update_ms = 200,
	k_stale_update_ms = 1000,
	k_immediate_update = 0,

	k_constant_rate_player_count = 4,
	k_observer_packet_rate_count = 7,
	k_loss_history_bits = 32,
	k_quality_grade_count = 6,
	k_join_buffer_limit = 8,
	k_equal_level_index = k_maximum_matchmaking_level,
	k_first_variable_points_index = 120, // Seven levels below the opponent.
	k_first_capped_points_index = 135,   // Eight levels above the opponent.
	k_first_maximum_rating_level = 50,
	k_first_full_loss_level = 15,
	k_first_reduced_win_level = 41,
	k_first_zero_win_level = 51,
	k_network_configuration_version = 0x23
};

#define k_simulation_priority_distance 100.0f
#define k_voice_bits_per_extra_recipient 12288.0f
#define k_player_count_fraction_step 0.083333336f
#define k_control_expiry_seconds 2.0f
#define k_radio_silence_seconds 0.75f
#define k_radio_talk_limit_seconds 10.0f
#define k_minimum_pacing_seconds 1.0f
#define k_maximum_pacing_seconds 30.0f

enum
{
	/* The simulation: connection quality, results, joining and recovery. */
	k_best_delay_ms = 60,
	k_worst_delay_ms = 800,
	k_results_update_ms = 10000,
	k_simulation_join_ms = 60000,
	k_state_send_retry_ms = 2000,
	k_client_recovery_ms = 180000,

	/* The network observer: connecting, timeouts, traffic samples, budgets and probes. */
	k_no_initial_delay = 0,
	k_connection_retry_ms = 500,
	k_second_reconnect_retry_ms = 1000,
	k_third_reconnect_retry_ms = 2000,
	k_closed_channel_retry_ms = 15000,
	k_host_send_idle_ms = 1000,
	k_recent_send_ms = 2000,
	k_reliable_send_recency_ms = 500,
	k_acknowledgement_wait_ms = 2000,
	k_sustained_send_ms = 4000,
	k_blocked_channel_wait_ms = 1000,
	k_unused_channel_wait_ms = 5000,
	k_receive_silence_ms = 10000,
	k_minimum_burst_bytes = 200,
	k_traffic_window_ms = 2000,
	k_maximum_sample_span_ms = 4000,
	k_standard_payload_bytes = 64,
	k_callback_payload_bytes = 96,
	k_budget_update_ms = 1000,
	k_budget_reduction_wait_ms = 5000,
	k_probe_round_ms = 2000,
	k_startup_window_ms = 1000,
	k_initial_delay_floor_ms = 320,
	k_bandwidth_cycle_ms = 5000,
	k_probe_readiness_ms = 1500,
	k_rate_measurement_ms = 1500,
	k_shared_reduction_wait_ms = 20000,
	k_measurement_hold_ms = 60000,
	k_default_probe_tolerance_ms = 160,
	k_callback_probe_tolerance_ms = 40,
	k_callback_reduction_tolerance_ms = 120,
	k_baseline_delay_step_ms = 10,
	k_probe_reset_wait_ms = 8000,

	/* The bandwidth estimate, then parties, matchmaking and the registered round. */
	k_minimum_measurement_ms = 300000,
	k_session_transfer_and_departure_ms = 10000,
	k_join_reservation_ms = 3000,
	k_reservation_retry_ms = 100,
	k_join_cancel_retry_ms = 100,
	k_gather_extension_ms = 60000,
	k_search_extension_ms = 60000,
	k_base_search_ms = 240000,
	k_admission_wait_seconds = 8,
	k_maximum_scored_session_seconds = 180,
	k_partial_results_wait_ms = 5000,
	k_search_probe_expiry_ms = 20000,
	k_missing_player_wait_ms = 10000,
	k_round_registration_seconds = 300,

	/* Statistics, membership updates, listings, probe replies and irrelevant events. */
	k_statistics_reread_ms = 5000,
	k_membership_update_ms = 2000,
	k_listing_creation_retry_ms = 10000,
	k_match_listing_update_ms = 15000,
	k_probe_reply_update_ms = 100,
	k_irrelevant_event_expiry_ms = 20000,

	/* Joining, leaving, changing hosts, clocks, connecting, acknowledgements and retransmission. */
	k_join_request_retry_ms = 1000,
	k_join_wait_ms = 8000,
	k_join_abort_retry_ms = 200,
	k_join_abort_wait_ms = 1000,
	k_member_properties_grace_ms = 6000,
	k_leave_request_wait_ms = 1500,
	k_leave_request_retry_ms = 500,
	k_host_proposal_wait_ms = 3000,
	k_host_change_wait_ms = 10000,
	k_host_transition_ms = 12000,
	k_former_host_notification_ms = 5000,
	k_host_election_ms = 45000,
	k_election_peer_wait_ms = 4000,
	k_election_stability_ms = 6000,
	k_election_resend_ms = 1000,
	k_clock_sync_refresh_ms = 120000,
	k_clock_sync_retry_ms = 5000,
	k_handshake_retry_ms = 500,
	k_handshake_wait_ms = 2000,
	k_establishment_wait_ms = 6000,
	k_extra_message_retention_ms = 5000,
	k_minimum_timeout_margin_ms = 80,
	k_minimum_retransmission_ms = 150,
	k_initial_minimum_reply_ms = 9999,
	k_initial_average_reply_ms = 150,
	k_initial_reply_deviation_ms = 1000,
	k_initial_retransmission_ms = 200,
	k_backoff_increase_ms = 100,
	k_maximum_backoff_ms = 700,
	k_backoff_decrease_ms = 200,
	k_late_message_padding_ms = 400,

	/* Betrayals, memory sizes and clan information. */
	k_betrayal_decay_ms = 600000,
	k_boot_count_decay_ms = 3600000,
	k_distributed_heap_bytes = 1048576,
	k_single_connection_heap_bytes = 65536,
	k_clan_refresh_seconds = 600
};

// Sets the default priorities and send timeouts for simulation events.
// Events with a fixed priority skip distance scoring. With a timeout of NONE, an event can still expire if irrelevant.
// @retail 0x66db0
void network_configuration_set_event_defaults()
{
	// These player requests and reported actions have fixed priorities.
	EVENT_DEFAULTS[_simulation_event_player_boot].fixed_priority = 0.75f;
	EVENT_DEFAULTS[_simulation_event_player_boot].send_timeout = k_boot_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_weapon_pickup].fixed_priority = 0.75f;
	EVENT_DEFAULTS[_simulation_event_weapon_pickup].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_vehicle_entry].fixed_priority = 0.75f;
	EVENT_DEFAULTS[_simulation_event_vehicle_entry].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_grenade_release].fixed_priority = 0.6f;
	EVENT_DEFAULTS[_simulation_event_grenade_release].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_melee_damage].fixed_priority = 0.6f;
	EVENT_DEFAULTS[_simulation_event_melee_damage].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_device_touch].fixed_priority = 0.75f;
	EVENT_DEFAULTS[_simulation_event_device_touch].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_vehicle_flip].fixed_priority = 0.6f;
	EVENT_DEFAULTS[_simulation_event_vehicle_flip].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_vehicle_trick].fixed_priority = 0.35f;
	EVENT_DEFAULTS[_simulation_event_vehicle_trick].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_weapon_put_away].fixed_priority = 0.7f;
	EVENT_DEFAULTS[_simulation_event_weapon_put_away].send_timeout = NONE;
	EVENT_DEFAULTS[_simulation_event_weapon_drop].fixed_priority = 0.7f;
	EVENT_DEFAULTS[_simulation_event_weapon_drop].send_timeout = NONE;

	// The remaining events use the range between two priorities.
	EVENT_DEFAULTS[_simulation_event_melee_start].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_melee_start].minimum_priority = 0.5f;
	EVENT_DEFAULTS[_simulation_event_melee_start].maximum_priority = 0.75f;
	EVENT_DEFAULTS[_simulation_event_melee_start].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_vehicle_exit].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_vehicle_exit].minimum_priority = 0.5f;
	EVENT_DEFAULTS[_simulation_event_vehicle_exit].maximum_priority = 0.75f;
	EVENT_DEFAULTS[_simulation_event_vehicle_exit].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_grenade_start].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_grenade_start].minimum_priority = 0.5f;
	EVENT_DEFAULTS[_simulation_event_grenade_start].maximum_priority = 0.75f;
	EVENT_DEFAULTS[_simulation_event_grenade_start].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_weapon_fire].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_weapon_fire].minimum_priority = 0.35f;
	EVENT_DEFAULTS[_simulation_event_weapon_fire].maximum_priority = 0.7f;
	EVENT_DEFAULTS[_simulation_event_weapon_fire].send_timeout = k_weapon_fire_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_weapon_reload].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_weapon_reload].minimum_priority = 0.3f;
	EVENT_DEFAULTS[_simulation_event_weapon_reload].maximum_priority = 0.7f;
	EVENT_DEFAULTS[_simulation_event_weapon_reload].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_weapon_effect].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_weapon_effect].minimum_priority = 0.2f;
	EVENT_DEFAULTS[_simulation_event_weapon_effect].maximum_priority = 0.7f;
	EVENT_DEFAULTS[_simulation_event_weapon_effect].send_timeout = k_weapon_effect_timeout_ms;

	EVENT_DEFAULTS[_simulation_event_vehicle_board].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_vehicle_board].minimum_priority = 0.2f;
	EVENT_DEFAULTS[_simulation_event_vehicle_board].maximum_priority = 0.73f;
	EVENT_DEFAULTS[_simulation_event_vehicle_board].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_projectile_attached].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_projectile_attached].minimum_priority = 0.2f;
	EVENT_DEFAULTS[_simulation_event_projectile_attached].maximum_priority = 0.73f;
	EVENT_DEFAULTS[_simulation_event_projectile_attached].send_timeout = NONE;
	EVENT_DEFAULTS[_simulation_event_damage_aftermath].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_damage_aftermath].minimum_priority = 0.25f;
	EVENT_DEFAULTS[_simulation_event_damage_aftermath].maximum_priority = 0.73f;
	EVENT_DEFAULTS[_simulation_event_damage_aftermath].send_timeout = k_damage_and_game_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_game_engine].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_game_engine].minimum_priority = 0.15f;
	EVENT_DEFAULTS[_simulation_event_game_engine].maximum_priority = 0.73f;
	EVENT_DEFAULTS[_simulation_event_game_engine].send_timeout = k_damage_and_game_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_pickup].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_pickup].minimum_priority = 0.15f;
	EVENT_DEFAULTS[_simulation_event_pickup].maximum_priority = 0.73f;
	EVENT_DEFAULTS[_simulation_event_pickup].send_timeout = k_default_event_timeout_ms;

	// Damage to sections and surfaces shares a priority range with projectile effects and impacts.
	EVENT_DEFAULTS[_simulation_event_section_damage].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_section_damage].minimum_priority = 0.1f;
	EVENT_DEFAULTS[_simulation_event_section_damage].maximum_priority = 0.73f;
	EVENT_DEFAULTS[_simulation_event_section_damage].send_timeout = k_damage_and_game_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_surface_damage].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_surface_damage].minimum_priority = 0.1f;
	EVENT_DEFAULTS[_simulation_event_surface_damage].maximum_priority = 0.73f;
	EVENT_DEFAULTS[_simulation_event_surface_damage].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_projectile_effect].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_projectile_effect].minimum_priority = 0.1f;
	EVENT_DEFAULTS[_simulation_event_projectile_effect].maximum_priority = 0.73f;
	EVENT_DEFAULTS[_simulation_event_projectile_effect].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_projectile_impact].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_projectile_impact].minimum_priority = 0.1f;
	EVENT_DEFAULTS[_simulation_event_projectile_impact].maximum_priority = 0.73f;
	EVENT_DEFAULTS[_simulation_event_projectile_impact].send_timeout = k_default_event_timeout_ms;
	EVENT_DEFAULTS[_simulation_event_projectile_object_impact].maximum_distance = k_simulation_priority_distance;
	EVENT_DEFAULTS[_simulation_event_projectile_object_impact].minimum_priority = 0.1f;
	EVENT_DEFAULTS[_simulation_event_projectile_object_impact].maximum_priority = 0.73f;
	EVENT_DEFAULTS[_simulation_event_projectile_object_impact].send_timeout = k_default_event_timeout_ms;
}

// Sets the default weights and distances that rank the creation of each of the 17 kinds of entity.
// @retail 0x67090
void network_configuration_set_entity_creation_defaults()
{
	// Game rules and statistics use a fixed creation priority.
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].fixed_creation_priority = 0.7f;
	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].fixed_creation_priority = 0.7f;
	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].fixed_creation_priority = 0.7f;
	ENTITY_DEFAULTS[_simulation_entity_king_globals].fixed_creation_priority = 0.7f;
	ENTITY_DEFAULTS[_simulation_entity_territories_globals].fixed_creation_priority = 0.7f;
	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].fixed_creation_priority = 0.7f;
	ENTITY_DEFAULTS[_simulation_entity_statborg].fixed_creation_priority = 0.7f;

	// The remaining types have priority ranges. Distance matters only for entities with a live object.
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].minimum_creation_priority = 0.5f;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].maximum_creation_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].creation_maximum_distance = k_simulation_priority_distance;
	ENTITY_DEFAULTS[_simulation_entity_unit].minimum_creation_priority = 0.5f;
	ENTITY_DEFAULTS[_simulation_entity_unit].maximum_creation_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_unit].creation_maximum_distance = k_simulation_priority_distance;
	ENTITY_DEFAULTS[_simulation_entity_projectile].minimum_creation_priority = 0.4f;
	ENTITY_DEFAULTS[_simulation_entity_projectile].maximum_creation_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_projectile].creation_maximum_distance = k_simulation_priority_distance;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].minimum_creation_priority = 0.35f;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].maximum_creation_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].creation_maximum_distance = k_simulation_priority_distance;
	ENTITY_DEFAULTS[_simulation_entity_weapon].minimum_creation_priority = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_weapon].maximum_creation_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_weapon].creation_maximum_distance = k_simulation_priority_distance;
	ENTITY_DEFAULTS[_simulation_entity_item].minimum_creation_priority = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_item].maximum_creation_priority = 0.7f;
	ENTITY_DEFAULTS[_simulation_entity_item].creation_maximum_distance = k_simulation_priority_distance;
	ENTITY_DEFAULTS[_simulation_entity_generic].minimum_creation_priority = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_generic].maximum_creation_priority = 0.7f;
	ENTITY_DEFAULTS[_simulation_entity_generic].creation_maximum_distance = k_simulation_priority_distance;
	ENTITY_DEFAULTS[_simulation_entity_turret].minimum_creation_priority = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_turret].maximum_creation_priority = 0.65f;
	ENTITY_DEFAULTS[_simulation_entity_turret].creation_maximum_distance = k_simulation_priority_distance;
	ENTITY_DEFAULTS[_simulation_entity_device].minimum_creation_priority = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_device].maximum_creation_priority = 0.65f;
	ENTITY_DEFAULTS[_simulation_entity_device].creation_maximum_distance = k_simulation_priority_distance;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].minimum_creation_priority = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].maximum_creation_priority = 0.65f;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].creation_maximum_distance = k_simulation_priority_distance;
}

// Sets the default distances, periods and priorities that rank the updates of each kind of entity.
// Relevance ranges from 0 to 1. It normally falls with distance, but zoom can raise it for a unit.
// An observer's own entity scores 1. The update period is maximum_update_time up to low_relevance_threshold,
// minimum_update_time from high_relevance_threshold on, and a value between them otherwise.
// An update is early until the period has passed, then due, and stale from stale_update_time on. Relevance picks
// the early or due priority between its minimum and maximum. A stale update has a fixed base priority.
// An observer here is a player on the receiving machine. Updates of that player's own unit use observer_unit_priority.
// Death updates of other units use death_update_priority. A vehicle with a driver gets driven_vehicle_bonus
// even when its update is stale.
// @retail 0x67200
void network_configuration_set_entity_update_defaults()
{
	// Each game mode uses the same schedule for rule changes.
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].maximum_early_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].minimum_early_priority = 0.05f;
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].maximum_due_priority = 0.67f;
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].minimum_due_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].stale_update_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_slayer_globals].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].maximum_early_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].minimum_early_priority = 0.05f;
	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].maximum_due_priority = 0.67f;
	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].minimum_due_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].stale_update_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_ctf_globals].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].maximum_early_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].minimum_early_priority = 0.05f;
	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].maximum_due_priority = 0.67f;
	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].minimum_due_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].stale_update_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_oddball_globals].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_king_globals].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_king_globals].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_king_globals].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_king_globals].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_king_globals].maximum_early_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_king_globals].minimum_early_priority = 0.05f;
	ENTITY_DEFAULTS[_simulation_entity_king_globals].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_king_globals].maximum_due_priority = 0.67f;
	ENTITY_DEFAULTS[_simulation_entity_king_globals].minimum_due_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_king_globals].stale_update_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_king_globals].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_territories_globals].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_territories_globals].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_territories_globals].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_territories_globals].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_territories_globals].maximum_early_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_territories_globals].minimum_early_priority = 0.05f;
	ENTITY_DEFAULTS[_simulation_entity_territories_globals].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_territories_globals].maximum_due_priority = 0.67f;
	ENTITY_DEFAULTS[_simulation_entity_territories_globals].minimum_due_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_territories_globals].stale_update_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_territories_globals].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].maximum_early_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].minimum_early_priority = 0.05f;
	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].maximum_due_priority = 0.67f;
	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].minimum_due_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].stale_update_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_juggernaut_globals].update_maximum_distance = k_simulation_priority_distance;

	// Player records and statistics have higher minimum priorities than game rules.
	ENTITY_DEFAULTS[_simulation_entity_statborg].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_statborg].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_statborg].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_statborg].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_statborg].maximum_early_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_statborg].minimum_early_priority = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_statborg].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_statborg].maximum_due_priority = 0.67f;
	ENTITY_DEFAULTS[_simulation_entity_statborg].minimum_due_priority = 0.35f;
	ENTITY_DEFAULTS[_simulation_entity_statborg].stale_update_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_statborg].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].maximum_early_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].minimum_early_priority = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].maximum_due_priority = 0.67f;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].minimum_due_priority = 0.35f;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].stale_update_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_game_engine_player].update_maximum_distance = k_simulation_priority_distance;

	// Units, vehicles and projectiles can become due sooner than the other entities.
	ENTITY_DEFAULTS[_simulation_entity_unit].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_unit].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_unit].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_unit].maximum_update_time = k_unit_and_vehicle_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_unit].maximum_early_priority = 0.55f;
	ENTITY_DEFAULTS[_simulation_entity_unit].minimum_early_priority = 0.32f;
	ENTITY_DEFAULTS[_simulation_entity_unit].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_unit].maximum_due_priority = 0.7f;
	ENTITY_DEFAULTS[_simulation_entity_unit].minimum_due_priority = 0.55f;
	ENTITY_DEFAULTS[_simulation_entity_unit].stale_update_priority = 0.83f;
	ENTITY_DEFAULTS[_simulation_entity_unit].observer_unit_priority = 0.9f;
	ENTITY_DEFAULTS[_simulation_entity_unit].death_update_priority = 0.9f;
	ENTITY_DEFAULTS[_simulation_entity_unit].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_vehicle].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].maximum_update_time = k_unit_and_vehicle_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].maximum_early_priority = 0.55f;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].minimum_early_priority = 0.25f;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].maximum_due_priority = 0.7f;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].minimum_due_priority = 0.55f;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].stale_update_priority = 0.83f;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].driven_vehicle_bonus = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_vehicle].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_projectile].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_projectile].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_projectile].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_projectile].maximum_update_time = k_projectile_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_projectile].maximum_early_priority = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_projectile].minimum_early_priority = 0.3f;
	ENTITY_DEFAULTS[_simulation_entity_projectile].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_projectile].maximum_due_priority = 0.73f;
	ENTITY_DEFAULTS[_simulation_entity_projectile].minimum_due_priority = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_projectile].stale_update_priority = 0.82f;
	ENTITY_DEFAULTS[_simulation_entity_projectile].update_maximum_distance = k_simulation_priority_distance;

	// Updates to devices, weapons, items and generic objects take at least 200 milliseconds
	// to become due. They can still be sent earlier at a lower priority.
	ENTITY_DEFAULTS[_simulation_entity_device].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_device].low_relevance_threshold = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_device].minimum_update_time = k_minimum_spaced_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_device].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_device].maximum_early_priority = 0.23f;
	ENTITY_DEFAULTS[_simulation_entity_device].minimum_early_priority = 0.13f;
	ENTITY_DEFAULTS[_simulation_entity_device].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_device].maximum_due_priority = 0.67f;
	ENTITY_DEFAULTS[_simulation_entity_device].minimum_due_priority = 0.23f;
	ENTITY_DEFAULTS[_simulation_entity_device].stale_update_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_device].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_weapon].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_weapon].low_relevance_threshold = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_weapon].minimum_update_time = k_minimum_spaced_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_weapon].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_weapon].maximum_early_priority = 0.23f;
	ENTITY_DEFAULTS[_simulation_entity_weapon].minimum_early_priority = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_weapon].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_weapon].maximum_due_priority = 0.72f;
	ENTITY_DEFAULTS[_simulation_entity_weapon].minimum_due_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_weapon].stale_update_priority = 0.82f;
	ENTITY_DEFAULTS[_simulation_entity_weapon].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_item].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_item].low_relevance_threshold = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_item].minimum_update_time = k_minimum_spaced_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_item].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_item].maximum_early_priority = 0.23f;
	ENTITY_DEFAULTS[_simulation_entity_item].minimum_early_priority = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_item].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_item].maximum_due_priority = 0.67f;
	ENTITY_DEFAULTS[_simulation_entity_item].minimum_due_priority = 0.3f;
	ENTITY_DEFAULTS[_simulation_entity_item].stale_update_priority = 0.82f;
	ENTITY_DEFAULTS[_simulation_entity_item].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_generic].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_generic].low_relevance_threshold = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_generic].minimum_update_time = k_minimum_spaced_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_generic].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_generic].maximum_early_priority = 0.23f;
	ENTITY_DEFAULTS[_simulation_entity_generic].minimum_early_priority = 0.1f;
	ENTITY_DEFAULTS[_simulation_entity_generic].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_generic].maximum_due_priority = 0.67f;
	ENTITY_DEFAULTS[_simulation_entity_generic].minimum_due_priority = 0.3f;
	ENTITY_DEFAULTS[_simulation_entity_generic].stale_update_priority = 0.82f;
	ENTITY_DEFAULTS[_simulation_entity_generic].update_maximum_distance = k_simulation_priority_distance;

	// Turrets and breakable surfaces have no minimum delay.
	ENTITY_DEFAULTS[_simulation_entity_turret].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_turret].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_turret].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_turret].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_turret].maximum_early_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_turret].minimum_early_priority = 0.05f;
	ENTITY_DEFAULTS[_simulation_entity_turret].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_turret].maximum_due_priority = 0.63f;
	ENTITY_DEFAULTS[_simulation_entity_turret].minimum_due_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_turret].stale_update_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_turret].update_maximum_distance = k_simulation_priority_distance;

	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].high_relevance_threshold = 1.0f;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].low_relevance_threshold = 0.6f;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].minimum_update_time = k_immediate_update;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].maximum_update_time = k_default_update_period_ms;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].maximum_early_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].minimum_early_priority = 0.05f;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].stale_update_time = k_stale_update_ms;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].maximum_due_priority = 0.63f;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].minimum_due_priority = 0.2f;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].stale_update_priority = 0.8f;
	ENTITY_DEFAULTS[_simulation_entity_breakable_surface_group].update_maximum_distance = k_simulation_priority_distance;
}

// Sets the default priorities and timing for simulation events and entities, the update intervals for
// player controls, the limits for connection quality levels and the retry counts and timeouts for joining players.
// Distance and aim affect how much an update matters to a player.
// network_configuration_set_defaults sets the priorities for player controls separately.
// @retail 0x678d0
void network_configuration_set_simulation_defaults()
{
	// Zoom narrows the cone that earns a high relevance score.
	g_network_configuration.first_zoom_facing_cosine = 0.994f;
	g_network_configuration.first_zoom_relevance = 0.95f;
	g_network_configuration.second_zoom_facing_cosine = 0.999f;
	g_network_configuration.second_zoom_relevance = 1.0f;
	g_network_configuration.control_relevance_distance = k_simulation_priority_distance;
	g_network_configuration.fast_update_relevance = 1.0f;
	g_network_configuration.slow_update_relevance = 0.6f;
	g_network_configuration.minimum_control_update_time = k_immediate_update;
	g_network_configuration.maximum_control_update_time = k_default_update_period_ms;
	g_network_configuration.full_relevance_radius = 1.0f;
	g_network_configuration.full_relevance_cosine = 0.99f;
	g_network_configuration.minimum_facing_cosine = 0.5f;
	g_network_configuration.nearby_relevance_radius = 5.0f;

	// Grade the connection by its weakest measurement. Packet rates are per second. The two receive rates are
	// compared in bits per second, however small they look.
	g_network_configuration.quality_level_count = k_quality_grade_count;
	g_network_configuration.best_delay_time = k_best_delay_ms;
	g_network_configuration.worst_delay_time = k_worst_delay_ms;
	g_network_configuration.best_packet_rate = 20;
	g_network_configuration.worst_packet_rate = 2;
	g_network_configuration.best_receive_rate = 30;
	g_network_configuration.worst_receive_rate = 6;
	g_network_configuration.best_loss_percent = 0;
	g_network_configuration.worst_loss_percent = 20;

	// Set the results update interval, control expiry and join or recovery limits.
	g_network_configuration.results_update_time = k_results_update_ms;
	g_network_configuration.control_expiry_time = k_control_expiry_seconds;
	g_network_configuration.maximum_join_buffer_count = k_join_buffer_limit;
	g_network_configuration.simulation_join_time = k_simulation_join_ms;
	g_network_configuration.state_send_attempt_count = 3;
	g_network_configuration.state_send_retry_time = k_state_send_retry_ms;
	g_network_configuration.maximum_failed_join_count = 5;
	g_network_configuration.client_recovery_time = k_client_recovery_ms;

	// Set the priorities used to fill each outgoing packet.
	network_configuration_set_event_defaults();
	network_configuration_set_entity_creation_defaults();
	network_configuration_set_entity_update_defaults();
}

// Sets the network observer's default channel timeouts, bandwidth probes and rate limits.
// @retail 0x67a40
void network_configuration_set_observer_defaults()
{
	// Schedule address lookup, connection attempts and retries.
	OBSERVER_DEFAULTS.address_attempt_count = 1;
	OBSERVER_DEFAULTS.address_lookup_time = k_no_initial_delay;
	OBSERVER_DEFAULTS.connect_attempt_count = 3;
	OBSERVER_DEFAULTS.initial_connect_time = k_no_initial_delay;
	OBSERVER_DEFAULTS.first_connect_retry_time = k_connection_retry_ms;
	OBSERVER_DEFAULTS.second_connect_retry_time = k_connection_retry_ms;
	OBSERVER_DEFAULTS.reconnect_attempt_count = 4;
	OBSERVER_DEFAULTS.initial_reconnect_time = k_connection_retry_ms;
	OBSERVER_DEFAULTS.first_reconnect_retry_time = k_connection_retry_ms;
	OBSERVER_DEFAULTS.second_reconnect_retry_time = k_second_reconnect_retry_ms;
	OBSERVER_DEFAULTS.third_reconnect_retry_time = k_third_reconnect_retry_ms;
	OBSERVER_DEFAULTS.closed_channel_retry_time = k_closed_channel_retry_ms;

	// Distinguish idle channels from stalled sends and silent peers.
	OBSERVER_DEFAULTS.host_send_idle_time = k_host_send_idle_ms;
	OBSERVER_DEFAULTS.recent_send_time = k_recent_send_ms;
	OBSERVER_DEFAULTS.reliable_send_recency_time = k_reliable_send_recency_ms;
	OBSERVER_DEFAULTS.acknowledgement_wait_time = k_acknowledgement_wait_ms;
	OBSERVER_DEFAULTS.sustained_send_time = k_sustained_send_ms;
	OBSERVER_DEFAULTS.blocked_channel_wait_time = k_blocked_channel_wait_ms;
	OBSERVER_DEFAULTS.unused_channel_wait_time = k_unused_channel_wait_ms;
	OBSERVER_DEFAULTS.receive_silence_time = k_receive_silence_ms;

	// Choose a packet rate as a fraction of the frame rate.
	OBSERVER_DEFAULTS.reliable_window_threshold = 0.5f;
	OBSERVER_DEFAULTS.minimum_pacing_time = k_minimum_pacing_seconds;
	OBSERVER_DEFAULTS.maximum_pacing_time = k_maximum_pacing_seconds;
	OBSERVER_DEFAULTS.packet_rate_count = k_observer_packet_rate_count;
	OBSERVER_DEFAULTS.full_frame_rate_scale = 1.0f;
	OBSERVER_DEFAULTS.two_thirds_rate_scale = 0.6666667f;
	OBSERVER_DEFAULTS.half_frame_rate_scale = 0.5f;
	OBSERVER_DEFAULTS.third_frame_rate_scale = 0.33333334f;
	OBSERVER_DEFAULTS.quarter_frame_rate_scale = 0.25f;
	OBSERVER_DEFAULTS.fifth_frame_rate_scale = 0.2f;
	OBSERVER_DEFAULTS.tenth_frame_rate_scale = 0.1f;
	OBSERVER_DEFAULTS.minimum_burst_bytes = k_minimum_burst_bytes;

	// Limit the share of the packet available to voice according to the kind of channel.
	OBSERVER_DEFAULTS.active_callback_voice_share = 0.25f;
	OBSERVER_DEFAULTS.inactive_callback_voice_share = 0.5f;
	OBSERVER_DEFAULTS.standalone_voice_share = 0.75f;
	OBSERVER_DEFAULTS.voice_packet_rate = 12.0f;
	OBSERVER_DEFAULTS.unused_1594 = 2000;

	// Measure recent traffic and set the expected payload sizes.
	OBSERVER_DEFAULTS.traffic_window_time = k_traffic_window_ms;
	OBSERVER_DEFAULTS.outcome_sample_count = 30;
	OBSERVER_DEFAULTS.maximum_sample_span_time = k_maximum_sample_span_ms;
	OBSERVER_DEFAULTS.late_message_fraction = 0.5f;
	OBSERVER_DEFAULTS.standard_payload_bytes = k_standard_payload_bytes;
	OBSERVER_DEFAULTS.callback_payload_bytes = k_callback_payload_bytes;
	OBSERVER_DEFAULTS.target_frame_fraction = 0.33333334f;

	// Adjust the shared budget as channels become congested or recover. The first setting is the least bandwidth to
	// assume, in bits per second. The budget with its reserve, steps and margin is in units of 1,024 bits per second.
	OBSERVER_DEFAULTS.minimum_observer_bandwidth = 10240;
	OBSERVER_DEFAULTS.budget_update_time = k_budget_update_ms;
	OBSERVER_DEFAULTS.congested_channel_fraction = 0.5f;
	OBSERVER_DEFAULTS.congested_check_count = 3;
	OBSERVER_DEFAULTS.congestion_reduction_step = 40;
	OBSERVER_DEFAULTS.budget_reduction_wait_time = k_budget_reduction_wait_ms;
	OBSERVER_DEFAULTS.uncongested_check_count = 15;
	OBSERVER_DEFAULTS.maximum_check_count = 100;
	OBSERVER_DEFAULTS.initial_budget_reserve = 50;
	OBSERVER_DEFAULTS.minimum_shared_budget = 50;
	OBSERVER_DEFAULTS.budget_growth_margin = 15;
	OBSERVER_DEFAULTS.budget_growth_step = 8;
	OBSERVER_DEFAULTS.reads_rates_at_limit = true;

	// Set per-channel budget bounds, startup limits and the probe round interval.
	OBSERVER_DEFAULTS.probe_round_time = k_probe_round_ms;
	OBSERVER_DEFAULTS.minimum_channel_budget = 4096;
	OBSERVER_DEFAULTS.maximum_probe_budget = 71680;
	OBSERVER_DEFAULTS.startup_window_time = k_startup_window_ms;
	OBSERVER_DEFAULTS.initial_channel_budget = 30720;
	OBSERVER_DEFAULTS.unmeasured_budget_cap = 122880;
	OBSERVER_DEFAULTS.measured_budget_cap = 512000;
	OBSERVER_DEFAULTS.startup_channel_floor = 8192;
	OBSERVER_DEFAULTS.unused_1608 = 40;

	// Smooth delay, trigger backoff on packet loss and scale how long backoff lasts.
	OBSERVER_DEFAULTS.initial_delay_floor_time = k_initial_delay_floor_ms;
	OBSERVER_DEFAULTS.delay_smoothing_shift = 3;
	OBSERVER_DEFAULTS.loss_window_count = k_loss_history_bits;
	OBSERVER_DEFAULTS.backoff_loss_fraction = 0.1f;
	OBSERVER_DEFAULTS.backoff_delay_multiplier = 4;
	OBSERVER_DEFAULTS.backoff_budget_scale = 0.8f;
	OBSERVER_DEFAULTS.loss_penalty_increment = 10;
	OBSERVER_DEFAULTS.loss_penalty_threshold = 21;

	// Bound probe growth, bandwidth reductions and measurement cycle timings.
	OBSERVER_DEFAULTS.maximum_probe_increment = 3072;
	OBSERVER_DEFAULTS.probe_growth_fraction = 0.2f;
	OBSERVER_DEFAULTS.maximum_channel_reduction = 5120;
	OBSERVER_DEFAULTS.channel_reduction_fraction = 0.3f;
	OBSERVER_DEFAULTS.bandwidth_cycle_time = k_bandwidth_cycle_ms;
	OBSERVER_DEFAULTS.probe_readiness_time = k_probe_readiness_ms;
	OBSERVER_DEFAULTS.rate_measurement_time = k_rate_measurement_ms;
	OBSERVER_DEFAULTS.bandwidth_smoothing_shift = 3;
	OBSERVER_DEFAULTS.busiest_channel_margin = 6144;
	OBSERVER_DEFAULTS.shared_reduction_wait_time = k_shared_reduction_wait_ms;

	// Count sustained constrained or unconstrained periods and limit or rank bandwidth probes.
	OBSERVER_DEFAULTS.qualifying_receive_rate = 30720;
	OBSERVER_DEFAULTS.qualifying_channel_fraction = 0.75f;
	OBSERVER_DEFAULTS.measurement_hold_time = k_measurement_hold_ms;
	OBSERVER_DEFAULTS.maximum_probe_count = 6;
	OBSERVER_DEFAULTS.probe_channel_fraction = 0.5f;
	OBSERVER_DEFAULTS.maximum_probe_priority = 20.0f;
	OBSERVER_DEFAULTS.probe_priority_gain = 0;
	OBSERVER_DEFAULTS.probe_budget_penalty = 0.000390625f;

	// Set probe delay tolerances, failure thresholds and the wait before probing again.
	OBSERVER_DEFAULTS.default_probe_tolerance_time = k_default_probe_tolerance_ms;
	OBSERVER_DEFAULTS.callback_probe_tolerance_time = k_callback_probe_tolerance_ms;
	OBSERVER_DEFAULTS.callback_reduction_tolerance_time = k_callback_reduction_tolerance_ms;
	OBSERVER_DEFAULTS.reduction_failure_count = 3;
	OBSERVER_DEFAULTS.baseline_failure_count = 10;
	OBSERVER_DEFAULTS.baseline_delay_step_time = k_baseline_delay_step_ms;
	OBSERVER_DEFAULTS.constrained_cycle_count = 3;
	OBSERVER_DEFAULTS.probe_reset_wait_time = k_probe_reset_wait_ms;
}

// Fill in the minimum upload rate in bits per second for each number of direct voice recipients.
// The observer uses the table to limit how many machines receive this machine's voice directly.
// Up to one recipient requires no minimum. More require the base and a fixed rate for each recipient after the first.
__forceinline void voice_bandwidth_thresholds_initialize(s_voice_bandwidth_thresholds *thresholds, long base)
{
	thresholds->base = base;
	for (long i = 0; i <= MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (i <= 1)
		{
			thresholds->values[i] = 0;
		}
		else
		{
			thresholds->values[i] = thresholds->base + (i - 1) * real_to_long(k_voice_bits_per_extra_recipient);
		}
	}
}

// Sets the whole network configuration to its built-in defaults.
// Settings without an explicit default keep the zero value from the initial clear.
// @retail 0x66330
void network_configuration_set_defaults()
{
	s_network_configuration *configuration = &g_network_configuration;
	long i;
	long j;

	memset(configuration, 0, sizeof(*configuration));

	// Estimate available bandwidth and weigh it against latency when choosing a host. Cap both bandwidths
	// by member count before comparing them. A lead of 98,304 bits per second or of 80 milliseconds
	// is worth one point. The latency lead counts by its square.
	configuration->sample_trim_fraction = 0.25f;
	configuration->minimum_sample_count = 2;
	configuration->bandwidth_reserve = 20480;
	configuration->minimum_bandwidth_estimate = 51200;
	configuration->minimum_measurement_time = k_minimum_measurement_ms;
	configuration->maximum_unconstrained_fraction = 0.5f;
	configuration->probe_grace_count = 5;
	configuration->probe_growth_margin = 65536;
	configuration->estimate_growth_step = 32768;
	configuration->host_bandwidth_weight = 1.0172526e-05f;
	configuration->host_latency_scale = 0.0125f;
	configuration->host_latency_exponent = 2.0f;

	/* The bandwidth threshold by player count and the host cap by machine count. Up to four the rate for each
	   stays the same. From there to sixteen it grows, and the higher rate counts for each after the first. */
	for (i = 0; i <= MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		long player_threshold;
		long host_cap;

		if (i <= 1)
		{
			player_threshold = 0;
			host_cap = 0;
		}
		else
		{
			long threshold_per_player;
			long cap_per_machine;

			if (i < k_constant_rate_player_count)
			{
				threshold_per_player = 8192;
				cap_per_machine = 40960;
			}
			else
			{
				real player_count_fraction = (i - k_constant_rate_player_count) * k_player_count_fraction_step;
				threshold_per_player = real_to_long(player_count_fraction * 9216.0f + 8192.0f);
				cap_per_machine = real_to_long(player_count_fraction * 30720.0f + 40960.0f);
			}
			player_threshold = (i - 1) * threshold_per_player + 15360;
			host_cap = (i - 1) * cap_per_machine + 61440;
		}
		configuration->player_bandwidth_thresholds[i] = player_threshold;
		configuration->host_bandwidth_caps[i] = host_cap;
	}

	// Set capacity requirements for hosts, search and voice relays.
	configuration->minimum_host_player_count = 8;
	configuration->minimum_host_upload = 131072;
	configuration->minimum_host_download = 131072;
	configuration->host_bandwidth_margin = 10240;
	configuration->search_upload_threshold = 262144;
	configuration->search_download_threshold = 262144;
	configuration->minimum_relay_upload = 131072;
	configuration->minimum_relay_download = 131072;

	voice_bandwidth_thresholds_initialize(&configuration->voice_bandwidth_thresholds[_voice_bandwidth_active], 35840);
	voice_bandwidth_thresholds_initialize(&configuration->voice_bandwidth_thresholds[_voice_bandwidth_passive], 25600);

	// Allow time for parties to gather, transfer and join a session. The two extra times are limits for a random
	// adjustment. The game reads them as signed shorts, so 60000 becomes -5536 and never lengthens the wait.
	configuration->party_departure_time = k_session_transfer_and_departure_ms;
	configuration->party_transfer_time = k_session_transfer_and_departure_ms;
	configuration->join_reservation_time = k_join_reservation_ms;
	configuration->join_target_retry_time = k_reservation_retry_ms;
	configuration->join_cancel_retry_time = k_join_cancel_retry_ms;
	configuration->join_probe_bandwidth = 65536;
	configuration->match_transfer_time = k_session_transfer_and_departure_ms;
	configuration->extra_gather_time = k_gather_extension_ms;
	configuration->base_search_time = k_base_search_ms;
	configuration->extra_search_time = k_search_extension_ms;
	configuration->pending_request_count = 6;
	configuration->admission_wait_time = k_admission_wait_seconds;
	configuration->match_departure_time = k_session_transfer_and_departure_ms;
	configuration->is_strict_nat_restricted = false;
	configuration->strict_nat_search_count = 5;
	configuration->maximum_search_result_count = 150;
	configuration->unused_1bc = 3;

	// Score search results by fit, level, age and latency. A result must reach a minimum score to be chosen.
	// The minimum moves from the initial to the final one as the search widens its range of levels.
	configuration->initial_minimum_search_score = 200;
	configuration->final_minimum_search_score = 100;
	configuration->rewarded_level_gap = 4;
	configuration->equal_level_bonus = 100;
	configuration->level_bonus_baseline = 25;
	configuration->exact_fit_bonus = 50;
	configuration->maximum_scored_session_time = k_maximum_scored_session_seconds;
	configuration->session_age_weight = 2.0;
	configuration->host_upgrade_bonus = 100;
	// One score for each 100 milliseconds of the median round trip time, from 0 to 900. The search interpolates
	// between two of them and gives longer times the last one.
	configuration->latency_scores[0] = 100;
	configuration->latency_scores[1] = 80;
	configuration->latency_scores[2] = 50;
	configuration->latency_scores[3] = 0;
	configuration->latency_scores[4] = -100;
	configuration->latency_scores[5] = -200;
	configuration->latency_scores[6] = -200;
	configuration->latency_scores[7] = -200;
	configuration->latency_scores[8] = -200;
	configuration->latency_scores[9] = -200;

	// Only three languages earn a match bonus. Either side can double the mismatch penalty.
	bool language_bonus[k_language_count];
	memset(language_bonus, 0, sizeof(language_bonus));
	language_bonus[_language_japanese] = true;
	language_bonus[_language_korean] = true;
	language_bonus[_language_chinese] = true;
	memset(configuration->language_scores, 0, sizeof(configuration->language_scores));
	for (i = 0; i < k_language_count; i++)
	{
		for (j = 0; j < k_language_count; j++)
		{
			long language_score;

			if (language_bonus[i])
			{
				language_score = j == i ? 100 : -100;
			}
			else if (j == i)
			{
				language_score = 0;
			}
			else
			{
				language_score = language_bonus[j] ? -100 : -50;
			}
			configuration->language_scores[i][j] = language_score;
			configuration->language_scores[j][i] = language_score;
		}
	}

	// Limit the wait for results, probes and missing players. Then weigh the parties that ask to join a match:
	// a bonus for each second spent searching, up to maximum_wait_bonus, a bonus for filling a missing team and
	// a penalty for each level between the party's average and the match average.
	configuration->partial_results_wait_time = k_partial_results_wait_ms;
	configuration->search_probe_bandwidth = 65536;
	configuration->search_probe_expiry_time = k_search_probe_expiry_ms;
	configuration->missing_player_wait_time = k_missing_player_wait_ms;
	configuration->maximum_wait_bonus = 100;
	configuration->request_wait_weight = 5;
	configuration->party_team_bonus = 100;
	configuration->rating_gap_penalty = 50;
	configuration->round_registration_time = k_round_registration_seconds;

	/* The points for a win and a loss against one opponent, by the player's level minus the opponent's. A win
	   against a better player gives more, a loss against a worse one takes more. From a difference of eight
	   levels on it stays the same. */
	memset(configuration->win_points, 0, sizeof(configuration->win_points));
	for (i = 0; i < k_first_variable_points_index; i++)
	{
		configuration->win_points[i] = 180;
	}
	configuration->win_points[k_first_variable_points_index] = 170;
	configuration->win_points[121] = 160;
	configuration->win_points[122] = 150;
	configuration->win_points[123] = 140;
	configuration->win_points[124] = 130;
	configuration->win_points[125] = 120;
	configuration->win_points[126] = 110;
	configuration->win_points[k_equal_level_index] = 100;
	configuration->win_points[128] = 90;
	configuration->win_points[129] = 80;
	configuration->win_points[130] = 70;
	configuration->win_points[131] = 60;
	configuration->win_points[132] = 50;
	configuration->win_points[133] = 40;
	configuration->win_points[134] = 30;
	for (i = k_first_capped_points_index; i < k_level_difference_count; i++)
	{
		configuration->win_points[i] = 20;
	}
	for (i = 0; i < k_first_variable_points_index; i++)
	{
		configuration->loss_points[i] = -20;
	}
	configuration->loss_points[k_first_variable_points_index] = -30;
	configuration->loss_points[121] = -40;
	configuration->loss_points[122] = -50;
	configuration->loss_points[123] = -60;
	configuration->loss_points[124] = -70;
	configuration->loss_points[125] = -80;
	configuration->loss_points[126] = -90;
	configuration->loss_points[k_equal_level_index] = -100;
	configuration->loss_points[128] = -110;
	configuration->loss_points[129] = -120;
	configuration->loss_points[130] = -130;
	configuration->loss_points[131] = -140;
	configuration->loss_points[132] = -150;
	configuration->loss_points[133] = -160;
	configuration->loss_points[134] = -170;
	for (i = k_first_capped_points_index; i < k_level_difference_count; i++)
	{
		configuration->loss_points[i] = -180;
	}

	/* The rating that each level starts at. The levels after 49 share the maximum rating, so that
	   matchmaking_rating_get_level goes from 49 right to the highest level. */
	configuration->level_thresholds[0] = 0;
	configuration->level_thresholds[1] = 100;
	configuration->level_thresholds[2] = 200;
	configuration->level_thresholds[3] = 400;
	configuration->level_thresholds[4] = 600;
	configuration->level_thresholds[5] = 900;
	configuration->level_thresholds[6] = 1200;
	configuration->level_thresholds[7] = 1600;

	// Levels 8 through 39 climb by 500 points per level.
	{
		long rating_points = 2000;
		for (i = 8; i <= 39; i++)
		{
			configuration->level_thresholds[i] = rating_points;
			rating_points += 500;
		}
	}

	// The ten steps from level 39 to level 49 get progressively larger.
	{
		long curve_value = configuration->level_thresholds[39];
		curve_value += 600;
		configuration->level_thresholds[40] = curve_value;
		curve_value += 800;
		configuration->level_thresholds[41] = curve_value;
		curve_value += 1100;
		configuration->level_thresholds[42] = curve_value;
		curve_value += 1500;
		configuration->level_thresholds[43] = curve_value;
		curve_value += 2000;
		configuration->level_thresholds[44] = curve_value;
		curve_value += 2600;
		configuration->level_thresholds[45] = curve_value;
		curve_value += 3300;
		configuration->level_thresholds[46] = curve_value;
		curve_value += 4100;
		configuration->level_thresholds[47] = curve_value;
		curve_value += 5000;
		configuration->level_thresholds[48] = curve_value;
		curve_value += 6000;
		configuration->level_thresholds[49] = curve_value;
	}
	for (i = k_first_maximum_rating_level; i < (long)k_maximum_matchmaking_level + 1; i++)
	{
		configuration->level_thresholds[i] = k_maximum_rating_points;
	}

	/* The player's level scales the points for each opponent. Low levels lose a smaller
	   percentage of the loss points and high levels earn a smaller percentage of the win points. */
	configuration->loss_percentages[0] = 0;
	configuration->loss_percentages[1] = 5;
	configuration->loss_percentages[2] = 10;
	configuration->loss_percentages[3] = 20;
	configuration->loss_percentages[4] = 35;
	configuration->loss_percentages[5] = 45;
	configuration->loss_percentages[6] = 55;
	configuration->loss_percentages[7] = 60;
	configuration->loss_percentages[8] = 65;
	configuration->loss_percentages[9] = 70;
	configuration->loss_percentages[10] = 75;
	configuration->loss_percentages[11] = 80;
	configuration->loss_percentages[12] = 85;
	configuration->loss_percentages[13] = 90;
	configuration->loss_percentages[14] = 95;
	memset(&configuration->loss_percentages[k_first_full_loss_level], 100,
		sizeof(configuration->loss_percentages) - k_first_full_loss_level);
	memset(&configuration->win_percentages[0], 100, k_first_reduced_win_level);
	configuration->win_percentages[k_first_reduced_win_level] = 95;
	configuration->win_percentages[42] = 90;
	configuration->win_percentages[43] = 85;
	configuration->win_percentages[44] = 80;
	configuration->win_percentages[45] = 70;
	configuration->win_percentages[46] = 65;
	configuration->win_percentages[47] = 60;
	configuration->win_percentages[48] = 55;
	configuration->win_percentages[49] = 50;
	configuration->win_percentages[50] = 50;
	memset(&configuration->win_percentages[k_first_zero_win_level], 0,
		sizeof(configuration->win_percentages) - k_first_zero_win_level);

	memset(configuration->win_adjustments, 0, sizeof(configuration->win_adjustments));
	memset(configuration->loss_adjustments, 0, sizeof(configuration->loss_adjustments));

	// Limit rating changes and the frequency of membership and listing updates.
	configuration->statistics_reread_time = k_statistics_reread_ms;
	configuration->maximum_rating_change = 200;
	configuration->minimum_rating_change = -200;
	configuration->member_properties_update_time = k_membership_update_ms;
	configuration->player_add_retry_time = k_membership_update_ms;
	configuration->player_remove_retry_time = k_membership_update_ms;
	configuration->player_properties_update_time = k_membership_update_ms;
	configuration->listing_creation_retry_time = k_listing_creation_retry_ms;
	configuration->match_listing_update_time = k_match_listing_update_ms;
	configuration->probe_reply_update_time = k_probe_reply_update_ms;
	configuration->match_reply_bandwidth = 32768;
	configuration->party_reply_bandwidth = 32768;
	configuration->gameplay_reply_bandwidth = 16384;

	network_configuration_set_simulation_defaults();

	configuration->irrelevant_event_expiry_time = k_irrelevant_event_expiry_ms;

	// Score control changes separately from the entity and event updates.
	configuration->motion_only_priority = 0.5f;
	configuration->control_staleness_time = k_stale_update_ms;
	configuration->stale_control_priority = 0.84f;
	configuration->due_control_base = 0.62f;
	configuration->due_control_scale = 0.25f;
	configuration->early_control_base = 0.32f;
	configuration->early_control_scale = 0.3f;

	network_configuration_set_observer_defaults();

	// Allow retries while a peer joins or leaves.
	configuration->join_request_retry_time = k_join_request_retry_ms;
	configuration->join_channel_wait_time = k_join_wait_ms;
	configuration->join_state_wait_time = k_join_wait_ms;
	configuration->join_abort_retry_time = k_join_abort_retry_ms;
	configuration->join_abort_wait_time = k_join_abort_wait_ms;
	configuration->member_properties_grace_time = k_member_properties_grace_ms;
	configuration->leave_request_wait_time = k_leave_request_wait_ms;
	configuration->leave_request_retry_time = k_leave_request_retry_ms;

	// Set the time limits for a host handoff or an election by the peers.
	configuration->host_proposal_wait_time = k_host_proposal_wait_ms;
	configuration->successor_search_time = k_host_change_wait_ms;
	configuration->host_commit_wait_time = k_host_change_wait_ms;
	configuration->host_transition_time = k_host_transition_ms;
	configuration->former_host_notification_time = k_former_host_notification_ms;
	configuration->host_election_time = k_host_election_ms;
	configuration->election_peer_wait_time = k_election_peer_wait_ms;
	configuration->election_stability_time = k_election_stability_ms;
	configuration->election_resend_time = k_election_resend_ms;

	// Synchronize clocks and set deadlines for establishing a connection.
	configuration->clock_sync_refresh_time = k_clock_sync_refresh_ms;
	configuration->clock_sync_retry_time = k_clock_sync_retry_ms;
	configuration->connection_retry_time = k_handshake_retry_ms;
	configuration->connection_retry_count = 3;
	configuration->handshake_wait_time = k_handshake_wait_ms;
	configuration->establishment_wait_time = k_establishment_wait_ms;
	configuration->unused_16a4 = 5000;

	// Track acknowledgements and estimate retransmission times from round trips.
	configuration->sequence_clock_rate = 20;
	configuration->stale_ack_tolerance = 64;
	configuration->loss_sequence_gap = 3;
	configuration->extra_message_retention_time = k_extra_message_retention_ms;
	configuration->rtt_average_shift = 3;
	configuration->rtt_deviation_shift = 2;
	configuration->rtt_deviation_multiplier = 4;
	configuration->minimum_timeout_margin_time = k_minimum_timeout_margin_ms;
	configuration->minimum_retransmission_time = k_minimum_retransmission_ms;
	configuration->initial_minimum_reply_time = k_initial_minimum_reply_ms;
	configuration->initial_average_reply_time = k_initial_average_reply_ms;
	configuration->initial_reply_deviation_time = k_initial_reply_deviation_ms;
	configuration->initial_retransmission_time = k_initial_retransmission_ms;
	configuration->backoff_increase_time = k_backoff_increase_ms;
	configuration->maximum_backoff_time = k_maximum_backoff_ms;
	configuration->backoff_decrease_time = k_backoff_decrease_ms;
	configuration->late_message_rtt_multiplier = 3.0f;
	configuration->late_message_padding_time = k_late_message_padding_ms;
	configuration->unused_16f0 = 10000;

	// Limit how long a player can hold the radio channel.
	configuration->radio_silence_time = k_radio_silence_seconds;
	configuration->maximum_radio_talk_time = k_radio_talk_limit_seconds;
	configuration->can_restrict_voice_routing = false;
	configuration->unused_1700 = 350;
	configuration->unused_1704 = 600000;
	configuration->unused_1708 = false;

	// Let past betrayals and requests to boot a betrayer count less over time.
	configuration->betrayal_decay_time = k_betrayal_decay_ms;
	configuration->boot_count_decay_time = k_boot_count_decay_ms;
	configuration->betrayal_score_threshold = 2.9999f;
	configuration->maximum_prior_boot_count = 2;
	configuration->betrayal_assist_weight = 0.5f;

	// Reserve network memory and set the refresh interval for clan information.
	configuration->distributed_heap_size = k_distributed_heap_bytes;
	configuration->single_connection_heap_size = k_single_connection_heap_bytes;
	configuration->team_cache_expiry_time = k_clan_refresh_seconds;
	configuration->clan_member_refresh_time = k_clan_refresh_seconds;
}

// Loads the built-in settings and returns true to tell the caller that the request has usable defaults.
// The game calls this at network startup and when it cannot download the settings file.
// @retail 0x662e0
PRIVATE bool __stdcall network_configuration_initialize_defaults(s_pending_request *request)
{
	network_configuration_set_defaults();
	return true;
}

// Describes the online file that can replace these settings: its name, its version and the callback for the defaults.
// The version belongs to the file definition. The request receives the settings directly into the live table.
extern wchar_t const g_network_configuration_filename[];
s_online_file_definition g_network_configuration_file_definition =
{
	_online_storage_owner_game, g_network_configuration_filename, k_network_configuration_version, NULL,
	network_configuration_initialize_defaults, NULL, NULL
};

// online_logon_finish passes this request to the pending message queue.
s_pending_request g_network_configuration_online_file =
{
	&g_network_configuration_file_definition, 0, 0, _pending_request_kind_buffer, _pending_request_state_idle, 0, 0, NONE,
	{ NONE, NONE, 0 }, NONE, &g_network_configuration, sizeof(g_network_configuration), 0
};
