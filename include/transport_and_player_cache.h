#ifndef TRANSPORT_AND_PLAYER_CACHE_H
#define TRANSPORT_AND_PLAYER_CACHE_H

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
	bool is_measuring;  /* A bandwidth probe is pending until the next sample (bandwidth_estimate_begin_measurement and
   bandwidth_estimate_end_measurement). */
	byte field_1ce[2];
	long measurement_start_time;  /* Start time of that sample. */
	bool has_measured_rate;
	byte field_1d5[3];
	long estimated_bandwidth;  /* Estimated bandwidth reported at bandwidth_estimate_recalculate. */
	long player_limit;
};

typedef char assert_4cf790_layout[(
    offsetof(s_transport_and_bandwidth_globals, key_registry) == 0x44 &&
    offsetof(s_transport_and_bandwidth_globals, qos_attempts) == 0x148 &&
    offsetof(s_transport_and_bandwidth_globals, estimated_bandwidth) == 0x1d8 &&
    sizeof(s_transport_and_bandwidth_globals) == 0x1e0) ? 1 : -1];

extern s_transport_and_bandwidth_globals g_transport_and_bandwidth_globals;

/* the cache of recently met players at g_recent_players_file (src/recent_players_cache.cpp): its own
   object, the 0x8e4c bytes that player_configuration_cache_load reads from its file and
   player_configuration_cache_save writes back (a version, the checksum of the 0x8e44 bytes from the count on,
   the count, four list heads, then the entries) */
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


#endif
