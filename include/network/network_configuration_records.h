/* The network settings govern matchmaking, sessions, simulation updates, bandwidth and voice chat.
   s_network_configuration holds them all. The smaller records before it are its parts. Two of them,
   s_creation_settings and s_update_settings, are other views of the bytes of s_simulation_entity_settings.
   The game starts with built-in defaults. Xbox Live can replace them with network_configuration.dat. */

#ifndef NETWORK_CONFIGURATION_RECORDS_H
#define NETWORK_CONFIGURATION_RECORDS_H

#include "simulation_types.h"
#include "base_definitions.h"
#include "languages.h"
#include "network_observer_configuration.h"
#include "layout_checks.h"

enum
{
	_voice_bandwidth_passive,           /* outside a running game */
	_voice_bandwidth_active,            /* in a running game */

	k_voice_bandwidth_kind_count
};

enum
{
	k_network_bandwidth_table_size = 17, /* one entry for each count from zero through 16 */
	k_matchmaking_latency_score_count = 10,
	k_simulation_relevance_endpoint_count = 2,
	k_connection_quality_measurement_count = 4,
	k_quality_range_endpoint_count = 2
};

/* Matchmaking converts rating points to levels and awards points by the difference in levels. */
enum
{
	k_maximum_rating_points = 0x3fffffff,
	k_maximum_matchmaking_level = 127,

	k_level_difference_count = 2 * k_maximum_matchmaking_level + 1
};

struct s_pending_request;

/* The link uses these intervals in milliseconds while it connects and waits for acknowledgement. */
struct s_connection_config
{
	long retry_interval;
	long retry_count; /* A positive limit never stops the requests. They test handshake_count, which stays zero. */
	long connect_timeout;
	long establish_timeout;
};

/* The observer limits direct voice recipients by upload bandwidth in bits per second.
   The first recipient needs no minimum. Each additional recipient adds to the base rate. */
struct s_voice_bandwidth_thresholds
{
	long base;
	long values[k_network_bandwidth_table_size]; /* upload rate needed, by number of direct recipients */
};

/* The simulation ranks outgoing events by type. A positive fixed priority overrides the range
   based on relevance. Relevance measures how much an entity or position matters to the players on the
   receiving machine, from 0 to 1. It depends on their distance and where they aim. */
struct s_simulation_event_settings
{
	real fixed_priority;
	long send_timeout; /* milliseconds, or NONE for no deadline */
	union
	{
		real maximum_distance;
		long maximum_distance_bits;     /* what the event handler receives */
	};
	real minimum_priority;
	real maximum_priority;
};

CHECK_SIZE(s_simulation_event_settings, 0x14);

/* The simulation has one set of creation and update priorities per entity type. An entity is an object or another
   thing in the game that the host keeps the same on all machines. The packet writer tries higher priorities first.
   A smaller update can still go first if a larger one does not fit.
   Distances are in world units and update intervals in milliseconds. */
struct s_simulation_entity_settings
{
	real fixed_creation_priority;
	real creation_maximum_distance;
	real minimum_creation_priority;
	real maximum_creation_priority;
	byte fixed_update_priority_bytes[sizeof(real)]; /* s_update_settings reads this as a real. */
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

/* The update part of s_simulation_entity_settings. As relevance rises between the thresholds,
   the interval falls from update_times[1] to update_times[0] milliseconds. Each priority pair
   gives the values at relevance 0 and 1. early_priority counts before the interval expires,
   then due_priority until stale_update_time, then stale_update_priority.
   observer_unit_priority applies to the receiver's own units and takes precedence over death_update_priority,
   which applies when the update carries the dead flag. A vehicle with a driver gets driven_vehicle_bonus. */
struct s_update_settings
{
	real fixed_update_priority; /* A positive value bypasses the relevance and timing checks. */
	real update_maximum_distance;
	real relevance_thresholds[k_simulation_relevance_endpoint_count];
	long update_times[k_simulation_relevance_endpoint_count];
	real early_priority[k_simulation_relevance_endpoint_count];
	long stale_update_time;
	real due_priority[k_simulation_relevance_endpoint_count];
	real stale_update_priority;
	real observer_unit_priority;
	real death_update_priority;
	real driven_vehicle_bonus;
};

/* The creation part of s_simulation_entity_settings. creation_priority gives the values at relevance 0 and 1. */
struct s_creation_settings
{
	real fixed_creation_priority; /* A positive value bypasses the relevance check. */
	real creation_maximum_distance;
	real creation_priority[k_simulation_relevance_endpoint_count];
	byte update[sizeof(s_update_settings)]; /* Read as s_update_settings through a cast to match the original's code. */
};

CHECK_SIZE(s_simulation_entity_settings, 0x4c);
CHECK_SIZE(s_creation_settings, 0x4c);
CHECK_OFFSET(s_simulation_entity_settings, fixed_update_priority_bytes, offsetof(s_creation_settings, update));

/* The live settings. They start as the built-in defaults, and the online file can replace them.
   Times are in milliseconds unless marked otherwise,
   bandwidths in bits per second and distances in world units. Fields named unused_ receive defaults
   but have no readers. */
struct s_network_configuration
{
	byte online_file_header[0x10]; /* s_online_file_header of a downloaded file, zero in the built-in settings */

	/* The bandwidth estimator reads the next nine settings together as s_estimate_configuration. */
	real sample_trim_fraction; /* share discarded at each end of the sorted samples */
	long minimum_sample_count;
	long bandwidth_reserve;
	long minimum_bandwidth_estimate;
	long minimum_measurement_time;
	/* Helps decide whether a hosting measurement of sufficient length is saved. If either
	   measured rate falls below the estimate, the fraction of periods in which the observer
	   counts the connection as unconstrained must be below this limit.
	   The observer counts a period as unconstrained when enough active channels meet
	   their packet rate targets, with a delivery rate test for channels at their budget. */
	real maximum_unconstrained_fraction;
	long probe_grace_count; /* number of faster probes to ignore before raising the estimate */
	long probe_growth_margin;
	long estimate_growth_step;

	/* Host selection, player capacity and voice routing. Player bandwidth thresholds use the
	   player count. Host bandwidth caps use the number of machines in the session. */
	real host_bandwidth_weight;
	real host_latency_scale;
	real host_latency_exponent;
	long player_bandwidth_thresholds[k_network_bandwidth_table_size];
	long host_bandwidth_caps[k_network_bandwidth_table_size];
	long minimum_host_player_count;
	long minimum_host_upload;
	long minimum_host_download;
	long host_bandwidth_margin;
	long search_upload_threshold;
	long search_download_threshold;
	long minimum_relay_upload;
	long minimum_relay_download;
	s_voice_bandwidth_thresholds voice_bandwidth_thresholds[k_voice_bandwidth_kind_count];

	/* Moving parties into sessions and waiting for more players.
	   extra_gather_time and extra_search_time bound random adjustments to the two waits. Both default to
	   60000, which reads as -5536 in a signed short, so the adjustments can only shorten the waits.
	   The host holds requests from other parties until it has hosted longer than admission_wait_time
	   or has more than pending_request_count requests to choose from. */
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
	long admission_wait_time; /* seconds */
	long match_departure_time;
	bool is_strict_nat_restricted;
	byte padding_before_strict_nat_search_count[0x3];
	long strict_nat_search_count;
	byte unknown1b4[0x4];
	long maximum_search_result_count;
	long unused_1bc;

	/* Search scores interpolate between median round trips 100 ms apart, from 0 to 900 ms. */
	long latency_scores[k_matchmaking_latency_score_count];
	long initial_minimum_search_score; /* minimum score for a session before the level range widens */
	long final_minimum_search_score; /* the same at the widest range or in an unrestricted search */
	long rewarded_level_gap;
	long equal_level_bonus;
	long level_bonus_baseline;
	long language_scores[k_language_count][k_language_count]; /* searching party's language, then host's */
	long exact_fit_bonus;
	long maximum_scored_session_time; /* seconds */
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
	long round_registration_time; /* seconds */

	/* Index these two tables by player level minus opponent level plus k_maximum_matchmaking_level. */
	short win_points[k_level_difference_count];
	short loss_points[k_level_difference_count];

	/* Rating points needed to reach each level. On a drop of one level, keep the old level
	   while the rating is above the midpoint between the two thresholds. */
	long level_thresholds[k_maximum_matchmaking_level + 1];

	/* The player's own level selects the percentage and the adjustment added after scaling. */
	byte loss_percentages[k_maximum_matchmaking_level + 1];
	byte win_percentages[k_maximum_matchmaking_level + 1];
	short loss_adjustments[k_maximum_matchmaking_level + 1];
	short win_adjustments[k_maximum_matchmaking_level + 1];
	long statistics_reread_time;
	long maximum_rating_change;
	long minimum_rating_change;

	/* Session membership, listings and replies to probes. */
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

	/* Zoom can raise the relevance of a biped or vehicle in a player's line of aim for entity updates
	   and events. The receiving players' aim and distance from the unit determine the control update
	   interval. This calculation uses the unit's position without the zoom settings.
	   The last four settings also apply to events rated by position. */
	real first_zoom_facing_cosine;
	real second_zoom_facing_cosine;
	real first_zoom_relevance;
	real second_zoom_relevance;
	real control_relevance_distance;
	real fast_update_relevance;
	real slow_update_relevance;
	long minimum_control_update_time;
	long maximum_control_update_time;
	real full_relevance_radius;
	real full_relevance_cosine;
	real minimum_facing_cosine;
	real nearby_relevance_radius;

	/* The weakest of the four measurements sets the connection rating, from 1 to quality_level_count.
	   Each pair runs from best to worst. Rates are packets per second and received bits per second. */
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
		long quality_ranges[k_connection_quality_measurement_count][k_quality_range_endpoint_count];
	};

	/* Match results, player controls and joins in progress.
	   maximum_join_buffer_count limits simultaneous saved game transfers to synchronous clients.
	   state_send_attempt_count limits the attempts and state_send_retry_time sets the wait after a failure.
	   A client gives up after maximum_failed_join_count failures or client_recovery_time without running. */
	long results_update_time;
	real control_expiry_time; /* seconds */
	long maximum_join_buffer_count;
	long simulation_join_time;
	long state_send_attempt_count;
	long state_send_retry_time;
	long maximum_failed_join_count;
	long client_recovery_time;

	/* simulation_definitions_register assigns the indices into these tables. */
	s_simulation_event_settings simulation_event_settings[number_of_simulation_events];
	union
	{
		s_simulation_entity_settings simulation_entity_settings[number_of_simulation_entity_types];
		s_creation_settings creation_settings[number_of_simulation_entity_types];
	};
	/* Expire events without a timeout after this interval if their priority is nonpositive. */
	long irrelevant_event_expiry_time;
	/* Priorities for sending unit controls. Motion alone has a fixed priority, and so do controls last
	   sent at least control_staleness_time ago. Other controls get the base plus the scale times the
	   relevance. The due pair applies once the update interval has passed, the early pair before that. */
	real motion_only_priority;
	long control_staleness_time;
	real stale_control_priority;
	real due_control_base;
	real due_control_scale;
	real early_control_base;
	real early_control_scale;

	/* Joining, leaving, changing hosts and synchronizing clocks. */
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

	s_network_observer_configuration observer;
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

	/* Packet acknowledgements and retransmission. The shifts smooth round-trip times and deviations. */
	long unused_16a4;
	long sequence_clock_rate; /* sequence numbers per second when choosing the initial sequence */
	long stale_ack_tolerance; /* how far an acknowledgement can trail the send window, in packets */
	long loss_sequence_gap; /* sequence gap that counts as loss before the timeout */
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
	long unused_16f0;

	/* Voice chat. A radio transmission ends after this much silence with both radio buttons released
	   or at the talk limit. On a machine that is not the simulation host, can_restrict_voice_routing
	   lets congestion send voice by relay. */
	real radio_silence_time; /* seconds */
	real maximum_radio_talk_time; /* seconds */
	bool can_restrict_voice_routing;
	byte padding_before_unused_1700[0x3];
	long unused_1700;
	long unused_1704;
	bool unused_1708;
	byte padding_before_betrayal_decay_time[0x3];

	/* Limits on betraying teammates and on asking to boot a betrayer. The betrayal score and the count of
	   boot requests each fall by one when their decay time passes. A score that reaches the threshold
	   marks the player. */
	dword betrayal_decay_time;
	dword boot_count_decay_time;
	real betrayal_score_threshold;
	long maximum_prior_boot_count; /* A player with this many prior boot requests may still make another. */
	real betrayal_assist_weight; /* The score is truncated before and after adding this. The default 0.5 adds nothing. */

	long distributed_heap_size; /* bytes */
	long single_connection_heap_size; /* bytes */
	long team_cache_expiry_time; /* seconds */
	long clan_member_refresh_time; /* seconds */
};

CHECK_OFFSET(s_network_configuration, observer, 0x14a0);
CHECK_SIZE(s_network_configuration, 0x1730);

/* The file request receives the download directly into g_network_configuration. */
extern s_network_configuration g_network_configuration;
extern s_pending_request g_network_configuration_online_file;

/* Initialize the network configuration from the file's defaults callback.
   If the callback exists, run it and set both the data and defaults flags to its result.
   Without a callback, leave the flags unchanged. */
void network_configuration_initialize();

/* Clear the live configuration and fill in the built-in settings. */
void network_configuration_set_defaults();

#endif
