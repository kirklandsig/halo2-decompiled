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
	/* Tells whether the title has a network address */
	bool has_own_address;
	/* Holds the full network address of this console as other consoles need it */
	byte title_xnet_address[36];
	byte field_27;
	/* Holds the IP address of this console, or zeros when it has none */
	byte title_ip_address[20];
	byte hardware_address[6];
	byte field_42[2];
	/* Holds the eight slots for registered session keys and their identifiers */
	byte key_registry[256];
	/* Tells whether the pool of QoS attempts may be used */
	bool are_qos_attempts_available;
	byte field_145[3];
	/* Holds the pool of the QoS attempts, up to 32 at a time */
	s_record_pool *qos_attempts;
	long field_14c;
	/* Tells whether the bandwidth estimate has been set up */
	bool is_estimator_initialized;
	byte field_151[3];
	/* Points to the network observer whose traffic is measured and which receives the estimate */
	s_network_observer *observer;
	/* Points to the settings of the estimate, which begin with the share of samples trimmed at each end */
	real *estimate_configuration;
	/* Tells whether the saved samples have been copied from the preferences */
	bool has_loaded_samples;
	byte field_15d[3];
	/* Holds the last eight probe rates and the last eight measured pairs of rates, with their counts */
	long bandwidth_samples[27];
	/* Tells whether the bandwidth is estimated, which is from online logon to logoff */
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
	/* Holds the checksum of the cache from its entry count on */
	long checksum;
	/* Holds the number of players in the cache, 350 at most */
	long entry_count;
	/* Holds the index of the entry used last, the head of the use order, or -1 */
	long newest_used_index;
	/* Holds the index of the entry unused for longest, which a full cache drops first, or -1 */
	long oldest_used_index;
	/* Holds the index of the player met last, where lists of recent players start, or -1 */
	long newest_met_index;
	/* Holds the index of the entry at the end of the order of last meeting, or -1 */
	long oldest_met_index;
	byte entries[350 * 104];
};

typedef char assert_4cf970_layout[(
    offsetof(s_recent_players_file, entry_count) == 0x8 &&
    offsetof(s_recent_players_file, entries) == 0x1c &&
    sizeof(s_recent_players_file) == 0x8e4c) ? 1 : -1];

extern s_recent_players_file g_recent_players_file;


#endif
