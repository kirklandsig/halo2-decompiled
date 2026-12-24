#pragma once

#include "base_definitions.h"
#include <stddef.h>

struct s_record_pool;
struct s_network_observer;

struct s_transport_and_bandwidth_globals
{
	byte is_address_cache_ready;
	bool is_title_address_resolved;
	bool has_own_address;
	byte title_xnet_address[36];
	byte field_27;
	byte title_ip_address[20];
	byte hardware_address[6];
	byte field_42[2];
	byte key_registry[256];
	bool are_qos_attempts_available;
	byte field_145[3];
	s_record_pool *qos_attempts;
	long field_14c;
	bool is_estimator_initialized;
	byte field_151[3];
	s_network_observer *observer;
	real *estimate_configuration;
	bool has_loaded_samples;
	byte field_15d[3];
	long bandwidth_samples[27];
	bool is_estimation_enabled;
	bool is_measuring;  /* A bandwidth probe is pending until the next sample (0x7f260 and 0x7f2a0). */
	byte field_1ce[2];
	long measurement_start_time;  /* Start time of that sample. */
	bool has_measured_rate;
	byte field_1d5[3];
	long estimated_bandwidth;  /* Estimated bandwidth reported at 0x7f410. */
	long player_limit;
};

typedef char assert_4cf790_layout[(
    offsetof(s_transport_and_bandwidth_globals, key_registry) == 0x44 &&
    offsetof(s_transport_and_bandwidth_globals, qos_attempts) == 0x148 &&
    offsetof(s_transport_and_bandwidth_globals, estimated_bandwidth) == 0x1d8 &&
    sizeof(s_transport_and_bandwidth_globals) == 0x1e0) ? 1 : -1];

/* Full-width addresses name the complete blocks. The shorter names below address their fields. */
extern s_transport_and_bandwidth_globals g_transport_and_bandwidth_globals;

/* the cache of recently met players at 0x4cf970 (src/recent_players_cache.cpp): its own
   object, the 0x8e4c bytes that 0x7fa40 reads from its file and 0x7fb50 writes back
   (a version, the checksum of the 0x8e44 bytes from the count on, the count, four
   list heads, then the entries) */
struct s_recent_players_file
{
	long format_version;
	long checksum;
	long entry_count;
	long newest_used_index;
	long oldest_used_index;
	long newest_met_index;
	long oldest_met_index;
	byte entries[350 * 104];
};

typedef char assert_4cf970_layout[(
    offsetof(s_recent_players_file, entry_count) == 0x8 &&
    offsetof(s_recent_players_file, entries) == 0x1c &&
    sizeof(s_recent_players_file) == 0x8e4c) ? 1 : -1];

extern s_recent_players_file g_recent_players_file;

#define g_transport_address_cache_initialized (g_transport_and_bandwidth_globals.is_address_cache_ready)
#define g_transport_title_address_resolved (g_transport_and_bandwidth_globals.is_title_address_resolved)
#define g_transport_has_own_address (g_transport_and_bandwidth_globals.has_own_address)
#define g_transport_title_xnet_address (*(XNADDR *)g_transport_and_bandwidth_globals.title_xnet_address)
#define g_transport_title_ip_address (*(s_network_address_and_port *)g_transport_and_bandwidth_globals.title_ip_address)
#define g_transport_hardware_address (g_transport_and_bandwidth_globals.hardware_address)
#define g_transport_key_registry (*(s_xnet_registry_entry (*)[8])g_transport_and_bandwidth_globals.key_registry)
#define g_qos_attempts_available (g_transport_and_bandwidth_globals.are_qos_attempts_available)
#define g_qos_attempts (g_transport_and_bandwidth_globals.qos_attempts)
#define g_bandwidth_estimate_initialized (g_transport_and_bandwidth_globals.is_estimator_initialized)
#define g_bandwidth_estimate_observer (g_transport_and_bandwidth_globals.observer)
#define g_bandwidth_estimate_configuration (g_transport_and_bandwidth_globals.estimate_configuration)
#define g_bandwidth_estimate_samples_loaded (g_transport_and_bandwidth_globals.has_loaded_samples)
#define g_bandwidth_estimate_samples (g_transport_and_bandwidth_globals.bandwidth_samples)
#define g_bandwidth_estimate_enabled (g_transport_and_bandwidth_globals.is_estimation_enabled)
#define g_bandwidth_estimate_measuring (g_transport_and_bandwidth_globals.is_measuring)
#define g_bandwidth_estimate_measurement_start_time (g_transport_and_bandwidth_globals.measurement_start_time)
#define g_bandwidth_estimate_measured (g_transport_and_bandwidth_globals.has_measured_rate)
#define g_bandwidth_estimate_rate (g_transport_and_bandwidth_globals.estimated_bandwidth)
#define g_bandwidth_estimate_player_limit (g_transport_and_bandwidth_globals.player_limit)
#define g_player_configuration_cache_version (g_recent_players_file.format_version)
#define g_player_configuration_cache_checksum (g_recent_players_file.checksum)
#define g_player_configuration_cache_count (g_recent_players_file.entry_count)
#define g_player_configuration_cache_newest_used (g_recent_players_file.newest_used_index)
#define g_player_configuration_cache_oldest_used (g_recent_players_file.oldest_used_index)
#define g_player_configuration_cache_newest_met (g_recent_players_file.newest_met_index)
#define g_player_configuration_cache_oldest_met (g_recent_players_file.oldest_met_index)
#define g_player_configuration_cache_entries (*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)
